/* r01a_font.c — 이미지 읽기 · 글꼴 · 글자 크기
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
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

/* tlc = 타일맵 레이어 (픽셀은 조각마다 따로 · 아래) */
struct Img {
    const char *path;
    unsigned char *px;
    int w, h;
    int loaded, failed;
    SDL_Texture *tex, *sil, *up;
    const unsigned char *src;
    size_t srcLen;
    int owned;
    struct TLC *tlc;
    SDL_Texture *lod[4];
    unsigned ver;
    int hot, raw;
};

static int imgLoad(Img *im) {
    if (im->tlc) return 0; /* 타일맵 레이어는 한 장의 픽셀이 없음 (tlDraw 가 조각으로 그림) */
    if (im->loaded) return !im->failed;
    im->loaded = 1;
    if (!im->px) {
        int n;
        im->px = stbi_load_from_memory(im->src, (int)im->srcLen, &im->w, &im->h, &n, 4);
        if (!im->px) {
            im->failed = 1;
            return 0;
        }
    }
    return 1;
}

Img *rd_image(const char *path, int *w, int *h, int *failed) {
    Img *im = jb_calloc(sizeof(Img));
    im->path = path;
    size_t len;
    const unsigned char *b = proj_bytes(path, &len);
    if (!b) {
        *failed = 1;
        return im;
    }
    im->src = b;
    im->srcLen = len;
    int n;
    if (!stbi_info_from_memory(b, (int)len, &im->w, &im->h, &n)) {
        im->failed = 1;
        im->loaded = 1;
        *failed = 1;
        return im;
    }
    *w = im->w;
    *h = im->h;
    *failed = 0;
    return im;
}

/* ---------- 글꼴 ---------- */
/* web: wasm 판의 기본 글꼴 (브라우저 글꼴 · 글자 모양은 JS 가 그림) */
typedef struct {
    stbtt_fontinfo info;
    unsigned char *data;
    int ok;
    int synthBold;
    int web;
} Font;

/* 글꼴 함수 — EXE 는 stb_truetype 그대로 · wasm 판의 기본 글꼴 (web) 은 JS (jbwg.glyph_m · glyph) 로: 1000 단위 =
 * 글꼴 크기 (em) */
#ifdef JB_WASM
/* 앞으로 · 잉크 x0 y0 x1 y1 (위쪽 +) · 잉크 있음 */
__attribute__((import_module("jbwg"), import_name("glyph_m"))) void jbwg_glyph_m(int cp, float *out6);
/* 알파 · w h xo yo */
__attribute__((import_module("jbwg"), import_name("glyph"))) unsigned char *jbwg_glyph(int cp, double px, double fx,
                                                                                       int *out4);

typedef struct {
    int cp;
    float m[6];
} GM;

static GM GMC[4096];

static const float *webM(int cp) {
    unsigned h = (unsigned)cp * 2654435761u >> 20;
    for (int i = 0; i < 4096; i++) {
        GM *g = &GMC[(h + i) & 4095];
        if (g->cp == cp + 1) return g->m;
        if (!g->cp) {
            g->cp = cp + 1;
            jbwg_glyph_m(cp, g->m);
            return g->m;
        }
    }
    static float z[6];
    jbwg_glyph_m(cp, z);
    return z;
}

#define WEBF(f) ((f)->web)
#else
#define WEBF(f) 0

static const float *webM(int cp) {
    (void)cp;
    static float z[6];
    return z;
}

static unsigned char *jbwg_glyph(int cp, double px, double fx, int *o) {
    (void)cp;
    (void)px;
    (void)fx;
    (void)o;
    return NULL;
}
#endif
static int fFind(Font *f, int cp) { return WEBF(f) ? 1 : stbtt_FindGlyphIndex(&f->info, cp); }

static int fKern(Font *f, int a, int b) { return WEBF(f) ? 0 : stbtt_GetCodepointKernAdvance(&f->info, a, b); }

static void fHM(Font *f, int cp, int *adv, int *lsb) {
    if (WEBF(f)) {
        const float *m = webM(cp);
        *adv = (int)(m[0] + 0.5f);
        *lsb = (int)m[1];
    } else stbtt_GetCodepointHMetrics(&f->info, cp, adv, lsb);
}

static int fBox(Font *f, int cp, int *x0, int *y0, int *x1, int *y1) {
    if (WEBF(f)) {
        const float *m = webM(cp);
        if (!m[5]) return 0;
        *x0 = (int)floorf(m[1]);
        *y0 = (int)floorf(m[2]);
        *x1 = (int)ceilf(m[3]);
        *y1 = (int)ceilf(m[4]);
        return 1;
    }
    return stbtt_GetCodepointBox(&f->info, cp, x0, y0, x1, y1);
}

static unsigned char *fBitmap(Font *f, float sc, float fx, int cp, int *w, int *h, int *xo, int *yo) {
    if (WEBF(f)) {
        int o[4] = {0};
        unsigned char *b = jbwg_glyph(cp, sc * 1000.0, fx, o);
        *w = o[0];
        *h = o[1];
        *xo = o[2];
        *yo = o[3];
        return b;
    }
    return stbtt_GetCodepointBitmapSubpixel(&f->info, sc, sc, fx, 0, cp, w, h, xo, yo);
}

static Font userF, defF;
static int defTried;
static char userKey[512];

static int fontFromBytes(Font *f, const unsigned char *b, size_t len, int idx, int own) {
    unsigned char *d = own ? (unsigned char *)b : jb_alloc(len);
    if (!own) memcpy(d, b, len);
    stbtt_guard(d, len);
    int off = stbtt_GetFontOffsetForIndex(d, idx);
    if (off < 0 || !stbtt_InitFont(&f->info, d, off)) return 0;
    f->data = d;
    f->ok = 1;
    return 1;
}

static unsigned char *readFile(const char *p, size_t *len) {
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = jb_alloc(n + 1);
    *len = fread(b, 1, n, f);
    fclose(f);
    stbtt_guard(b, *len);
    return b;
}

/* ttc 안에서 한글(가)을 가진 글꼴 (Noto CJK 는 KR 을 고름) */
static int ttcPickKR(unsigned char *d) {
    int n = stbtt_GetNumberOfFonts(d);
    int best = 0;
    for (int i = 0; i < n && i < 16; i++) {
        stbtt_fontinfo fi;
        int off = stbtt_GetFontOffsetForIndex(d, i);
        if (off < 0 || !stbtt_InitFont(&fi, d, off)) continue;
        int len;
        const char *nm = stbtt_GetFontNameString(&fi, &len, STBTT_PLATFORM_ID_MICROSOFT, STBTT_MS_EID_UNICODE_BMP,
                                                 STBTT_MS_LANG_ENGLISH, 1);
        if (nm) {
            char b[256] = "";
            int k = 0;
            for (int q = 1; q < len && k < 255; q += 2) b[k++] = nm[q];
            b[k] = 0;
            if (strstr(b, " KR") || strstr(b, "Korean")) return i;
        }
        if (stbtt_FindGlyphIndex(&fi, 0xAC00) && !best) best = i;
    }
    return best;
}
#if defined(__linux__) && !defined(JB_WASM) && !defined(JB_CONSOLE)
#include <dlfcn.h>

/* fontconfig (dlopen · 없으면 건너뜀): 이 PC 에 깔린 한글 글꼴 (굵게) — 배포판마다 다른 경로 대신 */
static int fcKorean(char *out, size_t cap, int *idx) {
    void *h = dlopen("libfontconfig.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!h) return 0;
    void *(*init)(void) = (void *(*)(void))dlsym(h, "FcInitLoadConfigAndFonts");
    void *(*pcreate)(void) = (void *(*)(void))dlsym(h, "FcPatternCreate");
    int (*addS)(void *, const char *, const unsigned char *) =
        (int (*)(void *, const char *, const unsigned char *))dlsym(h, "FcPatternAddString");
    int (*addI)(void *, const char *, int) = (int (*)(void *, const char *, int))dlsym(h, "FcPatternAddInteger");
    int (*subst)(void *, void *, int) = (int (*)(void *, void *, int))dlsym(h, "FcConfigSubstitute");
    void (*defsub)(void *) = (void (*)(void *))dlsym(h, "FcDefaultSubstitute");
    void *(*match)(void *, void *, int *) = (void *(*)(void *, void *, int *))dlsym(h, "FcFontMatch");
    int (*getS)(void *, const char *, int, unsigned char **) =
        (int (*)(void *, const char *, int, unsigned char **))dlsym(h, "FcPatternGetString");
    int (*getI)(void *, const char *, int, int *) =
        (int (*)(void *, const char *, int, int *))dlsym(h, "FcPatternGetInteger");
    void (*pdestroy)(void *) = (void (*)(void *))dlsym(h, "FcPatternDestroy");
    int ok = 0;
    if (init && pcreate && addS && addI && subst && defsub && match && getS && getI && pdestroy) {
        void *cfg = init(), *p = cfg ? pcreate() : NULL;
        if (p) {
            /* FC_WEIGHT_BOLD */
            addS(p, "family", (const unsigned char *)"sans-serif");
            addS(p, "lang", (const unsigned char *)"ko");
            addI(p, "weight", 200);
            subst(cfg, p, 0);
            defsub(p); /* FcMatchPattern */
            int res = 0;
            void *m = match(cfg, p, &res);
            unsigned char *file = NULL;
            if (m && getS(m, "file", 0, &file) == 0 && file) {
                snprintf(out, cap, "%s", (const char *)file);
                *idx = 0;
                getI(m, "index", 0, idx);
                ok = 1;
            }
            if (m) pdestroy(m);
            pdestroy(p);
        }
    }
    dlclose(h);
    return ok;
}
#endif
static void loadDefault(void) {
    if (defTried) return;
    defTried = 1;
#ifdef JB_WASM
    defF.ok = 1;
    defF.web = 1;
    return; /* 브라우저 글꼴 (웹 판과 같은 600 굵기 · system-ui … Noto Sans KR) */
#endif
#ifdef JB_CONSOLE
    /* 콘솔에 든 글꼴 */
    {
        size_t n = 0;
        const unsigned char *b = jbp_font(&n);
        if (b && n && fontFromBytes(&defF, b, n, stbtt_GetNumberOfFonts(b) > 1 ? ttcPickKR(b) : 0, 0)) return;
    }
#endif
    const char *envp = getenv("JB_FONT");
    char exe[1024];
    snprintf(exe, sizeof exe, "%s/fonts/default.ttf", JB_EXE_DIR);
    const char *cands[] = {envp,
                           exe,
                           "/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc",
                           "/usr/share/fonts/noto-cjk/NotoSansCJK-Bold.ttc",
                           "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Bold.ttc",
                           "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
                           "/usr/share/fonts/truetype/nanum/NanumGothicBold.ttf",
                           "/usr/share/fonts/truetype/nanum/NanumGothic.ttf",
                           "/System/Library/Fonts/AppleSDGothicNeo.ttc",
                           "/Library/Fonts/AppleGothic.ttf",
                           "C:/Windows/Fonts/malgunbd.ttf",
                           "C:/Windows/Fonts/malgun.ttf",
                           "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                           NULL};
    int nc = (int)(sizeof cands / sizeof *cands);
    for (int i = 0; i < nc; i++) {
#if defined(__linux__) && !defined(JB_WASM) && !defined(JB_CONSOLE)
        /* 알려진 한글 글꼴이 없으면 DejaVu (한글 없음) 전에 fontconfig 가 고른 글꼴 — 한글 글자가 실제로 있을 때만 */
        if (i == nc - 2) {
            char fp[1024];
            int fi = 0;
            if (fcKorean(fp, sizeof fp, &fi)) {
                size_t len;
                unsigned char *b = readFile(fp, &len);
                if (b) {
                    stbtt_fontinfo t;
                    int off = stbtt_GetFontOffsetForIndex(b, fi);
                    if (off >= 0 && stbtt_InitFont(&t, b, off) && stbtt_FindGlyphIndex(&t, 0xAC00) &&
                        fontFromBytes(&defF, b, len, fi, 1))
                        return;
                    stbtt_guard(b, 0);
                    free(b);
                }
            }
        }
#endif
        if (!cands[i]) continue;
        size_t len;
        unsigned char *b = readFile(cands[i], &len);
        if (!b) continue;
        int idx = stbtt_GetNumberOfFonts(b) > 1 ? ttcPickKR(b) : 0;
        if (fontFromBytes(&defF, b, len, idx, 1)) return;
        free(b);
    }
    fprintf(
        stderr,
        "⚠ 기본 글꼴을 찾지 못했습니다 — 글자는 dis.setFont 로 정한 글꼴로만 그립니다 (JB_FONT=경로.ttf 로 정할 수 있음)\n");
}

static int weightOf(Font *f) {
    unsigned int os2 = 0;
    const unsigned char *d = f->info.data;
    int nt = (d[f->info.fontstart + 4] << 8) | d[f->info.fontstart + 5];
    for (int i = 0; i < nt; i++) {
        const unsigned char *e = d + f->info.fontstart + 12 + 16 * i;
        if (!memcmp(e, "OS/2", 4)) os2 = (e[8] << 24) | (e[9] << 16) | (e[10] << 8) | e[11];
    }
    if (!os2) return 400;
    return (d[os2 + 4] << 8) | d[os2 + 5];
}

int rd_set_font(const char *path) {
    if (!strcmp(userKey, path)) return 1;
    size_t len;
    const unsigned char *b = proj_bytes(path, &len);
    if (!b) return 0;
    Font f;
    memset(&f, 0, sizeof f);
    if (!fontFromBytes(&f, b, len, 0, 0)) return 0;
    f.synthBold = weightOf(&f) < 600;
    userF = f;
    snprintf(userKey, sizeof userKey, "%s", path);
    extern void rd_font_changed(void);
    rd_font_changed();
    return 1;
}

static Font *fontFor(int cp) {
    loadDefault();
    if (userF.ok && fFind(&userF, cp)) return &userF;
    if (defF.ok && fFind(&defF, cp)) return &defF;
    return userF.ok ? &userF : defF.ok ? &defF : NULL;
}

static int u8next(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    int c = *p;
    if (c < 0x80) {
        (*s)++;
        return c;
    }
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
    c &= 0x3F >> n;
    for (int i = 1; i <= n && p[i]; i++) c = (c << 6) | (p[i] & 0x3F);
    *s += n + 1;
    return c;
}

/* 한 줄의 폭 · 잉크 범위 (px 크기 = CSS font-size px) */
typedef struct {
    double width, inkL, inkR, asc, desc;
} LineM;

static double emScale(Font *f, double px) {
    return WEBF(f) ? px / 1000.0 : stbtt_ScaleForMappingEmToPixels(&f->info, (float)px);
}

static double boldExtra(Font *f, double px) { /* 가짜 굵게 (Chrome · FreeType): 굵기 = 글꼴 크기 / 24 */
    if (!f->synthBold) return 0;
    return px / 24;
}

static LineM lineMeasure(const char *t, double px) {
    LineM m = {0, 1e9, -1e9, 0, 0};
    double x = 0;
    int prev = 0;
    Font *pf = NULL;
    for (const char *s = t; *s;) {
        int cp = u8next(&s);
        Font *f = fontFor(cp);
        if (!f) continue;
        double sc = emScale(f, px);
        if (pf == f && prev) x += fKern(f, prev, cp) * sc;
        int adv, lsb;
        fHM(f, cp, &adv, &lsb);
        int x0, y0, x1, y1;
        if (fBox(f, cp, &x0, &y0, &x1, &y1)) {
            double eb = boldExtra(f, px) / 2;
            m.inkL = fmin(m.inkL, x + x0 * sc - eb);
            m.inkR = fmax(m.inkR, x + x1 * sc + eb);
            m.asc = fmax(m.asc, y1 * sc + eb);
            m.desc = fmax(m.desc, -y0 * sc + eb);
        }
        x += adv * sc;
        prev = cp;
        pf = f;
    }
    m.width = x;
    if (m.inkL > m.inkR) {
        m.inkL = 0;
        m.inkR = 0;
    }
    return m;
}

typedef struct {
    double k, asc, desc;
} FK;

static FK fkCache;
static int fkOk;

void rd_font_changed(void) { fkOk = 0; }

float *rd_text_mask(const char *text, double px, int *W, int *H);

static FK fontK(void) {
    if (fkOk) return fkCache;
    LineM a = lineMeasure("H가", 100), d = lineMeasure("gjpy", 100);
    double asc = a.asc ? a.asc : 72, desc = d.desc ? d.desc : 20, h = fmax(1, asc + desc);
    fkCache.k = h / 100;
    fkCache.asc = asc / h;
    fkCache.desc = desc / h;
    fkOk = 1;
    return fkCache;
}

double rd_measure(const char *t, double size) {
    FK k = fontK();
    return lineMeasure(t, size / k.k).width;
}

/* 글자 그림: RGBA (위에서 아래) — 편집기 textImg 와 같은 크기 · 자리 */
typedef struct {
    float x0, y0, x1, y1;
    char *url;
} LinkR; /* 링크 [[…]] 의 누를 자리 (글자 그림 픽셀 · 위에서 아래) */

typedef struct {
    SDL_Texture *tex;
    int W, H;
    double w, h;
    char *key;
    LinkR *lk;
    int nlk;
} TextImg;

static void dilate(float *m, int W, int H, double r) {
    if (r <= 0) return;
    int R = (int)ceil(r);
    float *o = jb_alloc(sizeof(float) * W * H);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float best = 0;
            for (int dy = -R; dy <= R; dy++) {
                int yy = y + dy;
                if (yy < 0 || yy >= H) continue;
                for (int dx = -R; dx <= R; dx++) {
                    int xx = x + dx;
                    if (xx < 0 || xx >= W) continue;
                    double d = sqrt((double)dx * dx + (double)dy * dy);
                    if (d > r + 0.5) continue;
                    float v = m[yy * W + xx];
                    if (d > r - 0.5) v *= (float)(r + 0.5 - d);
                    if (v > best) best = v;
                }
            }
            o[y * W + x] = best;
        }
    memcpy(m, o, sizeof(float) * W * H);
    free(o);
}

/* 링크 [[주소|색]] (lex.c 의 "\x1d주소\x1f#rrggbb\x1e"): 줄의 보이는 글자 + 바이트마다 색 · 링크 번호 — 편집기
 * textImg 의 링크 조각과 같음 */
typedef struct {
    unsigned *bc;
    int *bl;
    char **url;
    int nurl;
    unsigned *cb;
    LinkR *out;
    int nout, cap;
    double hp;
} LineLk;

static char *linkLine(const char *t, LineLk *L) {
    size_t n = strlen(t);
    char *o = jb_alloc(n + 1);
    size_t k = 0;
    L->bc = jb_calloc(sizeof(unsigned) * (n + 1));
    L->bl = jb_alloc(sizeof(int) * (n + 1));
    L->url = NULL;
    L->nurl = 0;
    for (size_t i = 0; i <= n; i++) L->bl[i] = -1;
    for (const char *p = t; *p;) {
        const char *a = strchr(p, 0x1d), *b = a ? strchr(a, 0x1f) : NULL, *e = b ? strchr(b, 0x1e) : NULL;
        if (!e) {
            size_t l = strlen(p);
            memcpy(o + k, p, l);
            k += l;
            break;
        }
        memcpy(o + k, p, (size_t)(a - p));
        k += (size_t)(a - p);
        /* 밑줄만: 첫 글자가 \x1c 이면 주소 없음 (누를 수 없음) · 색 칸이 비면 글자 색 그대로 — 입력 줄의 조합 중 글자 등 */
        int uo = a[1] == 0x1c;
        const char *ts = a + 1 + uo;
        unsigned c = uo ? 0 : 0xffd166;
        if (e - b == 8) c = (unsigned)strtoul(b + 2, NULL, 16);
        size_t un = (size_t)(b - ts);
        L->url = jb_realloc(L->url, sizeof(char *) * (L->nurl + 1));
        L->url[L->nurl] = uo ? NULL : jb_link_href(ts, un);
        for (size_t q = 0; q < un; q++) {
            L->bc[k + q] = c ? (c | 0x1000000u) : 0;
            L->bl[k + q] = L->nurl;
        }
        L->nurl++;
        memcpy(o + k, ts, un);
        k += un;
        p = e + 1;
    }
    o[k] = 0;
    return o;
}

static void drawLineMask(float *m, int W, int H, const char *t, double px, double cx, double baseline, LineLk *L) {
    LineM lm = lineMeasure(t, px);
    double x = cx - lm.width / 2;
    int prev = 0;
    Font *pf = NULL;
    int cur = -1;
    double lx0 = 0, lx1 = 0;
    unsigned lc = 0;
#define LK_END() \
    do { \
        if (L && cur >= 0) { \
            int y0 = (int)floor(baseline + L->hp * 0.1), th = (int)fmax(1, ceil(L->hp * 0.07)); \
            for (int yy = y0; yy < y0 + th; yy++) \
                for (int xx = (int)floor(lx0); xx < (int)ceil(lx1); xx++) \
                    if (xx >= 0 && yy >= 0 && xx < W && yy < H) { \
                        m[yy * W + xx] = 1; \
                        L->cb[yy * W + xx] = lc; \
                    } \
            if (L->url[cur]) { \
                if (L->nout == L->cap) { \
                    L->cap = L->cap ? L->cap * 2 : 4; \
                    L->out = jb_realloc(L->out, sizeof(LinkR) * L->cap); \
                } \
                LinkR *r_ = &L->out[L->nout++]; \
                r_->x0 = (float)lx0; \
                r_->x1 = (float)lx1; \
                r_->y0 = (float)(baseline - L->hp); \
                r_->y1 = (float)(baseline + L->hp * 0.3); \
                r_->url = jb_strdup(L->url[cur]); \
            } \
            cur = -1; \
        } \
    } while (0)
    for (const char *s = t; *s;) {
        size_t off = (size_t)(s - t);
        unsigned bc = L ? L->bc[off] : 0;
        if (L && L->bl[off] != cur) {
            LK_END();
            if (L->bl[off] >= 0) {
                cur = L->bl[off];
                lx0 = lx1 = x;
                lc = bc;
            }
        }
        int cp = u8next(&s);
        Font *f = fontFor(cp);
        if (!f) continue;
        double sc = emScale(f, px);
        if (pf == f && prev) x += fKern(f, prev, cp) * sc;
        int adv, lsb;
        fHM(f, cp, &adv, &lsb);
        int bw, bh, xo, yo;
        float fx = (float)(x - floor(x));
        unsigned char *bm = fBitmap(f, (float)sc, fx, cp, &bw, &bh, &xo, &yo);
        if (bm) {
            int gx = (int)floor(x) + xo, gy = (int)floor(baseline + 0.5) + yo;
            double eb = boldExtra(f, px) / 2;
            if (eb > 0) { /* 가짜 굵게: 이 글자만 조금 두껍게 */
                int pad = (int)ceil(eb) + 1, W2 = bw + pad * 2, H2 = bh + pad * 2;
                float *g = jb_calloc(sizeof(float) * W2 * H2);
                for (int yy = 0; yy < bh; yy++)
                    for (int xx = 0; xx < bw; xx++) g[(yy + pad) * W2 + xx + pad] = bm[yy * bw + xx] / 255.0f;
                dilate(g, W2, H2, eb);
                for (int yy = 0; yy < H2; yy++)
                    for (int xx = 0; xx < W2; xx++) {
                        int X = gx - pad + xx, Y = gy - pad + yy;
                        if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
                        float v = g[yy * W2 + xx];
                        float *d = &m[Y * W + X];
                        *d = *d + v - *d * v;
                        if (bc && v > 0) L->cb[Y * W + X] = bc;
                    }
                free(g);
            } else
                for (int yy = 0; yy < bh; yy++)
                    for (int xx = 0; xx < bw; xx++) {
                        int X = gx + xx, Y = gy + yy;
                        if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
                        float v = bm[yy * bw + xx] / 255.0f;
                        float *d = &m[Y * W + X];
                        *d = *d + v - *d * v;
                        if (bc && v > 0) L->cb[Y * W + X] = bc;
                    }
            free(bm); /* stbtt_FreeBitmap 과 같음 (STBTT_free = free) */
        }
        x += adv * sc;
        prev = cp;
        pf = f;
        if (cur >= 0) lx1 = x;
    }
    LK_END();
#undef LK_END
}

static void hexRGB(const char *h, int *r, int *g, int *b) {
    const char *x = h[0] == '#' ? h + 1 : h;
    char t[7];
    /* 여섯 자리 = 바로 (물은 꼭짓점마다 부름) */
    {
        unsigned v = 0;
        int k = 0;
        for (; k < 6; k++) {
            unsigned c = (unsigned char)x[k], d = c - '0';
            if (d > 9) {
                d = (c | 32) - 'a';
                if (d > 5) break;
                d += 10;
            }
            v = v << 4 | d;
        }
        if (k == 3 && !x[3]) {
            *r = (v >> 8 & 15) * 17;
            *g = (v >> 4 & 15) * 17;
            *b = (v & 15) * 17;
            return;
        }
        if (k == 6) {
            *r = v >> 16 & 255;
            *g = v >> 8 & 255;
            *b = v & 255;
            return;
        }
    }
    if (strlen(x) == 3) {
        t[0] = t[1] = x[0];
        t[2] = t[3] = x[1];
        t[4] = t[5] = x[2];
        t[6] = 0;
    } else snprintf(t, sizeof t, "%s", x);
    long n = strtol(t, NULL, 16);
    *r = n >> 16 & 255;
    *g = n >> 8 & 255;
    *b = n & 255;
}

/* 글자 가림 (mask) 을 만듦 — 크기는 편집기와 같은 W × H */
static const char *TM_AL; /* textImgMake 한 번에만: 줄마다 정렬 ('l' 'c' 'r' · 0 = 가운데) */

static float *textMask(const char *text, double sz, int outline, double s, int *pW, int *pH, float **outlineMask,
                       double *bw, double *bh, unsigned **colBuf, LinkR **links, int *nlinks) {
    FK fk = fontK();
    int n = 1;
    for (const char *p = text; *p; p++)
        if (*p == '\n') n++;
    double hp = sz * s, px = hp / fk.k, lh = hp * 1.2, ol = outline ? fmax(2, sz / 8) * s : 0;
    double bl = hp * (fk.asc - fk.desc) / 2;
    double hw = 1, ext = hp / 2;
    char **ls = jb_alloc(sizeof(char *) * n);
    {
        const char *p = text;
        for (int i = 0; i < n; i++) {
            const char *e = strchr(p, '\n');
            ls[i] = jb_strndup(p, e ? (size_t)(e - p) : strlen(p));
            p = e ? e + 1 : p + strlen(p);
        }
    }
    int hasLk = strchr(text, 0x1d) != NULL;
    LineLk *lk = hasLk ? jb_calloc(sizeof(LineLk) * n) : NULL;
    if (hasLk)
        for (int i = 0; i < n; i++) {
            char *pl = linkLine(ls[i], &lk[i]);
            free(ls[i]);
            ls[i] = pl;
            lk[i].hp = hp;
        }
    for (int i = 0; i < n; i++) {
        LineM m = lineMeasure(ls[i], px);
        double abL = m.width / 2 - m.inkL, abR = m.inkR - m.width / 2;
        hw = fmax(hw, fmax(m.width / 2, fmax(abL, abR)));
        ext = fmax(ext, fmax(m.asc - bl, m.desc + bl));
    }
    double padY = ext + ol + 2;
    int W = (int)fmax(1, ceil(hw * 2 + ol * 2 + 4)), H = (int)fmax(1, ceil(lh * (n - 1) + padY * 2));
#define LK_FREE() \
    do { \
        if (lk) { \
            for (int i = 0; i < n; i++) { \
                free(lk[i].bc); \
                free(lk[i].bl); \
                for (int q = 0; q < lk[i].nurl; q++) free(lk[i].url[q]); \
                free(lk[i].url); \
            } \
            free(lk); \
        } \
    } while (0)
    if ((double)W * H > 16e6) {
        for (int i = 0; i < n; i++) free(ls[i]);
        free(ls);
        LK_FREE();
        return NULL;
    }
    float *m = jb_calloc(sizeof(float) * W * H);
    unsigned *cb = hasLk ? jb_calloc(sizeof(unsigned) * W * H) : NULL;
    LinkR *out = NULL;
    int nout = 0, cap = 0;
    double y0 = H / 2.0 - (n - 1) * lh / 2 + bl;
    for (int i = 0; i < n; i++) {
        if (lk) {
            lk[i].cb = cb;
            lk[i].out = out;
            lk[i].nout = nout;
            lk[i].cap = cap;
        }
        double cx = W / 2.0;
        if (TM_AL && i < 32 && (TM_AL[i] == 'l' || TM_AL[i] == 'r')) {
            double lw = lineMeasure(ls[i], px).width;
            cx = TM_AL[i] == 'l' ? W / 2.0 - hw + lw / 2 : W / 2.0 + hw - lw / 2;
        }
        drawLineMask(m, W, H, ls[i], px, cx, y0 + i * lh, lk ? &lk[i] : NULL);
        if (lk) {
            out = lk[i].out;
            nout = lk[i].nout;
            cap = lk[i].cap;
        }
    }
    LK_FREE();
#undef LK_FREE
    if (colBuf) *colBuf = cb;
    else free(cb);
    if (links) {
        *links = out;
        *nlinks = nout;
    } else {
        for (int i = 0; i < nout; i++) free(out[i].url);
        free(out);
    }
    if (outlineMask) {
        if (ol > 0) {
            float *o = jb_alloc(sizeof(float) * W * H);
            memcpy(o, m, sizeof(float) * W * H);
            dilate(o, W, H, ol / 2);
            *outlineMask = o;
        } else *outlineMask = NULL;
    }
    for (int i = 0; i < n; i++) free(ls[i]);
    free(ls);
    *pW = W;
    *pH = H;
    *bw = W / s;
    *bh = H / s;
    return m;
}
