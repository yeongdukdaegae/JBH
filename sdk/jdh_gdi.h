/* jdh_gdi.h — GDI 그리기를 OS 공통 칸 (cv*) 으로 (헤더만 · jdh_plugin.h · jdh_port.h 다음에 include)
 *   Win32 GDI 로 그리던 플러그인을 옮길 때: 그리기 코드 (FillRect · DrawTextW · MoveToEx · Polygon · CreatePen …) 는
 *     그대로 두고
 *   그리기 함수 (JdhDrawFn) 맨 앞에서 jgBegin(h, cv, w, h, 창번호) 만 부르면 됨 — 같은 소스가 Windows · 리눅스에서
 *     cv* 로 그림
 *   되는 것: 붓 · 펜 (색 · 굵기 · 점선) · 글꼴 (CreateFontW → cvFont · 굵게 · 고정폭) · 사각형 · 둥근 사각형 · 타원 ·
 *     다각형 · 선 · 호 · 점 · 글 (DrawTextW 의
 *            가운데 · 오른쪽 · 세로 가운데 · 줄 바꿈 · 크기 재기 · … 줄임) · 글 너비 · 자르기 (IntersectClipRect ·
 *              SelectClipRgn) · 원점 옮기기 (SetViewportOrgEx)
 *   안 되는 것: 비트맵 DC (BitBlt · StretchBlt — 그림은 cvImage) · 세계 변환 · 창 (CreateWindowEx · 메시지 — 입력은
 *     JdhInputFn)
 *   창 번호 하나를 jgWin(번호) 로 HWND 처럼 쓰면 GetClientRect · InvalidateRect 가 그 창 크기 · cvRedraw 로 됨
 *   Windows 에서는 windows.h 의 같은 이름을 매크로로 jg* 로 바꿈 (이 헤더 뒤의 코드만) */
#ifndef JDH_GDI_H
#define JDH_GDI_H
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#ifndef _WIN32 /* 리눅스 · 맥: Win32 형식 · 상수 (그 값만) */
typedef long LONG;
typedef int BOOL;
typedef unsigned long DWORD;
typedef uintptr_t UINT_PTR;
typedef void *HBRUSH, *HPEN, *HFONT, *HGDIOBJ, *HRGN, *HBITMAP;

typedef struct {
    LONG x, y;
} POINT;

typedef struct {
    LONG cx, cy;
} SIZE;

typedef struct {
    LONG tmHeight, tmAscent, tmDescent, tmAveCharWidth;
} TEXTMETRICW;

typedef const wchar_t *LPCWSTR;
typedef wchar_t *LPWSTR;
#define TRUE 1
#define FALSE 0
#define GetRValue(c) ((int)((c) & 255))
#define GetGValue(c) ((int)(((c) >> 8) & 255))
#define GetBValue(c) ((int)(((c) >> 16) & 255))

enum {
    DT_TOP = 0,
    DT_LEFT = 0,
    DT_CENTER = 1,
    DT_RIGHT = 2,
    DT_VCENTER = 4,
    DT_BOTTOM = 8,
    DT_WORDBREAK = 0x10,
    DT_SINGLELINE = 0x20,
    DT_EXPANDTABS = 0x40,
    DT_NOCLIP = 0x100,
    DT_CALCRECT = 0x400,
    DT_NOPREFIX = 0x800,
    DT_END_ELLIPSIS = 0x8000
};

enum { PS_SOLID = 0, PS_DASH = 1, PS_DOT = 2, PS_GEOMETRIC = 0x10000, PS_ENDCAP_FLAT = 0x200 };

enum {
    WHITE_BRUSH = 0,
    BLACK_BRUSH = 4,
    NULL_BRUSH = 5,
    WHITE_PEN = 6,
    BLACK_PEN = 7,
    NULL_PEN = 8,
    DC_BRUSH = 18,
    DC_PEN = 19
};

enum {
    TRANSPARENT = 1,
    OPAQUE = 2,
    FW_NORMAL = 400,
    FW_SEMIBOLD = 600,
    FW_BOLD = 700,
    FIXED_PITCH = 1,
    DEFAULT_CHARSET = 1,
    CLEARTYPE_QUALITY = 5
};

enum {
    VK_BACK = 8,
    VK_TAB = 9,
    VK_RETURN = 13,
    VK_SHIFT = 16,
    VK_CONTROL = 17,
    VK_MENU = 18,
    VK_ESCAPE = 27,
    VK_SPACE = 32,
    VK_PRIOR = 33,
    VK_NEXT = 34,
    VK_END = 35,
    VK_HOME = 36,
    VK_LEFT = 37,
    VK_UP = 38,
    VK_RIGHT = 39,
    VK_DOWN = 40,
    VK_DELETE = 46,
    VK_NUMPAD0 = 0x60,
    VK_ADD = 0x6B,
    VK_SUBTRACT = 0x6D,
    VK_DECIMAL = 0x6E,
    VK_F1 = 0x70,
    VK_OEM_PLUS = 0xBB,
    VK_OEM_COMMA = 0xBC,
    VK_OEM_MINUS = 0xBD,
    VK_OEM_PERIOD = 0xBE,
    VK_OEM_4 = 0xDB,
    VK_OEM_6 = 0xDD,
    VK_F2 = 0x71,
    VK_F4 = 0x73,
    VK_NUMPAD1 = 0x61,
    VK_NUMPAD2,
    VK_NUMPAD3,
    VK_NUMPAD4,
    VK_NUMPAD5,
    VK_NUMPAD6,
    VK_NUMPAD7,
    VK_NUMPAD8,
    VK_NUMPAD9
};

enum { CP_UTF8 = 65001, HS_DIAGCROSS = 5 };
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <strings.h>
#include <time.h>
#define _snwprintf swprintf
#define _wcsicmp jpIcmp
#define _wcsnicmp jpNicmp
#define _stricmp strcasecmp
#define _wfopen(p, m) jpOpen((p), (m)[1] == L'b' ? ((m)[0] == L'w' ? "wb" : "rb") : ((m)[0] == L'w' ? "w" : "r"))

static int MulDiv(int a, int b, int c) { return c ? (int)(((long long)a * b + (c / 2)) / c) : -1; }

static DWORD GetTickCount(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (DWORD)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static int MultiByteToWideChar(unsigned cp, DWORD fl, const char *s, int n, wchar_t *o, int on) { /* CP_UTF8 만 */
    (void)cp;
    (void)fl;
    wchar_t *w = jpU2Wn(s, n < 0 ? -1 : n);
    if (!w) return 0;
    int L = (int)wcslen(w) + (n < 0 ? 1 : 0);
    if (o && on > 0) {
        int k = L < on ? L : on;
        memcpy(o, w, (size_t)k * sizeof(wchar_t));
        if (n < 0 && k == on) o[on - 1] = 0;
    }
    free(w);
    return L;
}

static int WideCharToMultiByte(unsigned cp, DWORD fl, const wchar_t *w, int n, char *o, int on, const char *d,
                               BOOL *u) {
    (void)cp;
    (void)fl;
    (void)d;
    (void)u;
    wchar_t *t = NULL;
    if (n >= 0) {
        t = (wchar_t *)malloc(((size_t)n + 1) * sizeof(wchar_t));
        if (!t) return 0;
        memcpy(t, w, (size_t)n * sizeof(wchar_t));
        t[n] = 0;
        w = t;
    }
    char *s = jpW2U(w);
    free(t);
    if (!s) return 0;
    int L = (int)strlen(s) + (n < 0 ? 1 : 0);
    if (o && on > 0) {
        int k = L < on ? L : on;
        memcpy(o, s, (size_t)k);
        if (n < 0 && k == on) o[on - 1] = 0;
    }
    free(s);
    return L;
}
#endif
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
typedef struct {
    JdhColor c;
    int w, style;
} JgPen;

static struct {
    const JdhHost *h;
    JdhCanvas *cv;
    int w, ht, id, ox, oy, mods;
    JdhColor dcBrush, dcPen, text;
    uintptr_t brush, pen, font;
    JgPen pens[256];
    int npen;
} JG;

#define JG_TAG(t, v) ((void *)(uintptr_t)(((uintptr_t)(t) << 28) | ((uintptr_t)(v) & 0x0FFFFFFFu)))
#define JG_T(o) ((int)(((uintptr_t)(o) >> 28) & 15))
#define JG_V(o) ((uintptr_t)(o) & 0x0FFFFFFFu)

/* 붓 (색) · 펜 (표 번호) · 글꼴 (종류 · 크기) · 미리 있는 붓 · 펜 · 영역 · 창 */
enum { JGT_BRUSH = 1, JGT_PEN, JGT_FONT, JGT_SBRUSH, JGT_SPEN, JGT_RGN, JGT_WIN, JGT_HATCH };

static void *jgWin(int id) { return JG_TAG(JGT_WIN, id); } /* 창 번호 → HWND 처럼 */

static void jgBegin(const JdhHost *h, JdhCanvas *cv, int w, int ht, int id) { /* 그리기 함수 맨 앞에서 */
    JG.h = h;
    JG.cv = cv;
    JG.w = w;
    JG.ht = ht;
    JG.id = id;
    JG.ox = JG.oy = 0;
    JG.dcBrush = RGB(255, 255, 255);
    JG.dcPen = 0;
    JG.text = 0;
    JG.brush = (uintptr_t)JG_TAG(JGT_SBRUSH, WHITE_BRUSH);
    JG.pen = (uintptr_t)JG_TAG(JGT_SPEN, BLACK_PEN);
    JG.font = 0;
}

/* 그리기 밖 (입력 · 크기) 에서 창 크기만 */
static void jgSize(const JdhHost *h, int w, int ht, int id) {
    JG.h = h;
    JG.w = w;
    JG.ht = ht;
    JG.id = id;
}

static void jgMods(int mods) { JG.mods = mods; } /* 입력마다: GetKeyState (Shift · Ctrl · Alt) 가 이것을 봄 */

/* 색 · 붓 · 펜 */
static JdhColor jgBrushC(uintptr_t b, int *none) {
    *none = 0;
    int t = JG_T((void *)b);
    unsigned v = (unsigned)JG_V((void *)b);
    if (t == JGT_BRUSH) return (JdhColor)v;
    if (t == JGT_SBRUSH) {
        if (v == NULL_BRUSH) {
            *none = 1;
            return 0;
        }
        if (v == DC_BRUSH) return JG.dcBrush;
        if (v == BLACK_BRUSH) return 0;
        return RGB(255, 255, 255);
    }
    *none = 1;
    return 0;
}

static JgPen jgPenOf(uintptr_t p, int *none) {
    JgPen r = {0, 1, PS_SOLID};
    *none = 0;
    int t = JG_T((void *)p);
    unsigned v = (unsigned)JG_V((void *)p);
    if (t == JGT_PEN) return JG.pens[v & 255];
    if (t == JGT_SPEN) {
        if (v == NULL_PEN) *none = 1;
        else if (v == DC_PEN) r.c = JG.dcPen;
        else if (v == WHITE_PEN) r.c = RGB(255, 255, 255);
        return r;
    }
    *none = 1;
    return r;
}

/* 빗금 = 반투명으로 (그 색 30 %) */
static HBRUSH jgCreateHatchBrush(int style, COLORREF c) {
    (void)style;
    return (HBRUSH)JG_TAG(JGT_HATCH, c & 0xFFFFFF);
}

static HBRUSH jgCreateSolidBrush(COLORREF c) { return (HBRUSH)JG_TAG(JGT_BRUSH, c & 0xFFFFFF); }

static HPEN jgCreatePen(int style, int w, COLORREF c) {
    int k = JG.npen++ & 255;
    JG.pens[k].c = c & 0xFFFFFF;
    JG.pens[k].w = w < 1 ? 1 : w;
    JG.pens[k].style = style & 15;
    return (HPEN)JG_TAG(JGT_PEN, k);
}

static HGDIOBJ jgGetStockObject(int i) {
    return i == NULL_PEN || i == DC_PEN || i == WHITE_PEN || i == BLACK_PEN ? (HGDIOBJ)JG_TAG(JGT_SPEN, i)
                                                                            : (HGDIOBJ)JG_TAG(JGT_SBRUSH, i);
}

static COLORREF jgSetDCBrushColor(void *dc, COLORREF c) {
    (void)dc;
    COLORREF o = JG.dcBrush;
    JG.dcBrush = c & 0xFFFFFF;
    return o;
}

static COLORREF jgSetDCPenColor(void *dc, COLORREF c) {
    (void)dc;
    COLORREF o = JG.dcPen;
    JG.dcPen = c & 0xFFFFFF;
    return o;
}

static COLORREF jgSetTextColor(void *dc, COLORREF c) {
    (void)dc;
    COLORREF o = JG.text;
    JG.text = c & 0xFFFFFF;
    return o;
}

static int jgSetBkMode(void *dc, int m) {
    (void)dc;
    (void)m;
    return TRANSPARENT;
}

static COLORREF jgSetBkColor(void *dc, COLORREF c) {
    (void)dc;
    (void)c;
    return 0;
}

static BOOL jgDeleteObject(void *o) {
    (void)o;
    return TRUE;
}

/* 글꼴: CreateFontW 의 높이 (음수 = 글자 높이 px) · 굵기 · 고정폭 → (종류 · px) */
static HFONT jgCreateFontW(int h, int w, int e, int o, int weight, DWORD it, DWORD ul, DWORD so, DWORD cs, DWORD op,
                           DWORD cp, DWORD q, DWORD pf, LPCWSTR face) {
    (void)w;
    (void)e;
    (void)o;
    (void)it;
    (void)ul;
    (void)so;
    (void)cs;
    (void)op;
    (void)cp;
    (void)q;
    int mono = (pf & 1) || (face && (wcsstr(face, L"Consolas") || wcsstr(face, L"Mono") || wcsstr(face, L"Courier"))),
        kind = mono            ? JDH_F_CODE
               : weight >= 600 ? JDH_F_BOLD
                               : JDH_F_UI,
        px = h < 0 ? -h
             : h   ? h
                   : 13;
    return (HFONT)JG_TAG(JGT_FONT, (kind << 12) | (px & 0xFFF));
}

static int jgFontId(void) {
    uintptr_t f = JG.font;
    if (!f) return JDH_F_UI;
    unsigned v = (unsigned)JG_V((void *)f);
    return JG.h->cvFont((int)(v >> 12), (int)(v & 0xFFF));
}

static HGDIOBJ jgSelectObject(void *dc, HGDIOBJ o) {
    (void)dc;
    int t = JG_T(o);
    uintptr_t old;
    if (t == JGT_BRUSH || t == JGT_SBRUSH) {
        if (t == JGT_SBRUSH) {
            unsigned v = (unsigned)JG_V(o);
            if (v == NULL_PEN || v == DC_PEN || v == WHITE_PEN || v == BLACK_PEN) {
                old = JG.pen;
                JG.pen = (uintptr_t)JG_TAG(JGT_SPEN, v);
                return (HGDIOBJ)old;
            }
        }
        old = JG.brush;
        JG.brush = (uintptr_t)o;
        return (HGDIOBJ)old;
    }
    if (t == JGT_PEN || t == JGT_SPEN) {
        old = JG.pen;
        JG.pen = (uintptr_t)o;
        return (HGDIOBJ)old;
    }
    if (t == JGT_FONT) {
        old = JG.font;
        JG.font = (uintptr_t)o;
        return (HGDIOBJ)(old ? old : (uintptr_t)JG_TAG(JGT_FONT, (JDH_F_UI << 12) | 13));
    }
    if (t == JGT_RGN || !o) {
        if (!o) JG.h->cvClip(JG.cv, 0, 0, -1, -1);
        else { /* 영역 = 사각형 (CreateRectRgn) */ }
        return NULL;
    }
    return NULL;
}

/* 좌표 (원점 옮기기 SetViewportOrgEx) */
#define JGX(x) ((int)(x) + JG.ox)
#define JGY(y) ((int)(y) + JG.oy)

static BOOL jgSetViewportOrgEx(void *dc, int x, int y, POINT *old) {
    (void)dc;
    if (old) {
        old->x = JG.ox;
        old->y = JG.oy;
    }
    JG.ox = x;
    JG.oy = y;
    return TRUE;
}

static POINT JGCUR;

static BOOL jgMoveToEx(void *dc, int x, int y, POINT *o) {
    (void)dc;
    if (o) *o = JGCUR;
    JGCUR.x = x;
    JGCUR.y = y;
    return TRUE;
}

static void jgSeg(int x0, int y0, int x1, int y1, JgPen p) {
    if (p.style == PS_SOLID) {
        if (p.w <= 1) JG.h->cvLine(JG.cv, JGX(x0), JGY(y0), JGX(x1), JGY(y1), p.c);
        else JG.h->cvLineT(JG.cv, JGX(x0), JGY(y0), JGX(x1), JGY(y1), p.w, p.c);
        return;
    }
    double dx = x1 - x0, dy = y1 - y0, L = sqrt(dx * dx + dy * dy);
    if (L < 1) return;
    double on = p.style == PS_DASH ? 6 : 1.5, off = p.style == PS_DASH ? 4 : 2.5;
    for (double t = 0; t < L; t += on + off) {
        double t2 = t + on > L ? L : t + on;
        JG.h->cvLineT(JG.cv, JGX(x0 + dx * t / L), JGY(y0 + dy * t / L), JGX(x0 + dx * t2 / L), JGY(y0 + dy * t2 / L),
                      p.w, p.c);
    }
}

static BOOL jgLineTo(void *dc, int x, int y) {
    (void)dc;
    int none;
    JgPen p = jgPenOf(JG.pen, &none);
    if (!none) jgSeg(JGCUR.x, JGCUR.y, x, y, p);
    JGCUR.x = x;
    JGCUR.y = y;
    return TRUE;
}

static BOOL jgPolyline(void *dc, const POINT *pt, int n) {
    (void)dc;
    int none;
    JgPen p = jgPenOf(JG.pen, &none);
    if (!none)
        for (int i = 0; i + 1 < n; i++) jgSeg(pt[i].x, pt[i].y, pt[i + 1].x, pt[i + 1].y, p);
    return TRUE;
}

static int jgFillRect(void *dc, const RECT *r, HBRUSH b) {
    (void)dc;
    int none;
    JdhColor c = jgBrushC((uintptr_t)b, &none);
    if (!none && r->right > r->left && r->bottom > r->top)
        JG.h->cvFill(JG.cv, JGX(r->left), JGY(r->top), (int)(r->right - r->left), (int)(r->bottom - r->top), c);
    return 1;
}

static int jgFrameRect(void *dc, const RECT *r, HBRUSH b) {
    (void)dc;
    int none;
    JdhColor c = jgBrushC((uintptr_t)b, &none);
    if (!none) JG.h->cvFrame(JG.cv, JGX(r->left), JGY(r->top), (int)(r->right - r->left), (int)(r->bottom - r->top), c);
    return 1;
}

static BOOL jgRectangle(void *dc, int l, int t, int r, int b) {
    (void)dc;
    int nb, np;
    JdhColor f = jgBrushC(JG.brush, &nb);
    JgPen p = jgPenOf(JG.pen, &np);
    if (!nb) JG.h->cvFill(JG.cv, JGX(l), JGY(t), r - l, b - t, f);
    if (!np) {
        for (int k = 0; k < p.w; k++) JG.h->cvFrame(JG.cv, JGX(l + k), JGY(t + k), r - l - 2 * k, b - t - 2 * k, p.c);
    }
    return TRUE;
}

static BOOL jgRoundRect(void *dc, int l, int t, int r, int b, int w, int h) {
    (void)dc;
    (void)h;
    int nb, np;
    JdhColor f = jgBrushC(JG.brush, &nb);
    JgPen p = jgPenOf(JG.pen, &np);
    JG.h->cvRound(JG.cv, JGX(l), JGY(t), r - l, b - t, w / 2, nb ? JDH_NOCOLOR : f, np ? JDH_NOCOLOR : p.c);
    return TRUE;
}

static BOOL jgEllipse(void *dc, int l, int t, int r, int b) {
    (void)dc;
    int nb, np;
    JdhColor f = jgBrushC(JG.brush, &nb);
    JgPen p = jgPenOf(JG.pen, &np);
    if (!nb) JG.h->cvEllipse(JG.cv, JGX(l), JGY(t), r - l, b - t, f, JDH_NOCOLOR);
    /* 굵은 테두리 = 겹친 고리 */
    if (!np)
        for (int k = 0; k < p.w && r - l > 2 * k && b - t > 2 * k; k++)
            JG.h->cvEllipse(JG.cv, JGX(l + k), JGY(t + k), r - l - 2 * k, b - t - 2 * k, JDH_NOCOLOR, p.c);
    return TRUE;
}

static BOOL jgPolygon(void *dc, const POINT *pt, int n) {
    (void)dc;
    if (n < 2) return FALSE;
    if (n > 256) n = 256;
    int xy[512], nb, np;
    JdhColor f = jgBrushC(JG.brush, &nb);
    JgPen p = jgPenOf(JG.pen, &np);
    for (int i = 0; i < n; i++) {
        xy[2 * i] = JGX(pt[i].x);
        xy[2 * i + 1] = JGY(pt[i].y);
    }
    if (JG_T((void *)JG.brush) == JGT_HATCH) {
        int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
        for (int i = 0; i < n; i++) {
            if (xy[2 * i] < x0) x0 = xy[2 * i];
            if (xy[2 * i] > x1) x1 = xy[2 * i];
            if (xy[2 * i + 1] < y0) y0 = xy[2 * i + 1];
            if (xy[2 * i + 1] > y1) y1 = xy[2 * i + 1];
        }
        /* 빗금 붓: 테두리만 (그림이 있는 면 표시) */
        (void)x0;
        (void)x1;
        (void)y0;
        (void)y1;
        JG.h->cvPoly(JG.cv, xy, n, JDH_NOCOLOR, np ? JDH_NOCOLOR : p.c);
        return TRUE;
    }
    JG.h->cvPoly(JG.cv, xy, n, nb ? JDH_NOCOLOR : f, np || p.w > 1 ? JDH_NOCOLOR : p.c);
    if (!np && p.w > 1)
        for (int i = 0; i < n; i++) jgSeg(pt[i].x, pt[i].y, pt[(i + 1) % n].x, pt[(i + 1) % n].y, p);
    return TRUE;
}

/* 시곗바늘 반대로 (GDI 기본) · 꺾은선으로 */
static BOOL jgArc(void *dc, int l, int t, int r, int b, int xs, int ys, int xe, int ye) {
    (void)dc;
    int none;
    JgPen p = jgPenOf(JG.pen, &none);
    if (none) return TRUE;
    double cx = (l + r) / 2.0, cy = (t + b) / 2.0, rx = (r - l) / 2.0, ry = (b - t) / 2.0;
    double a0 = atan2(-(ys - cy), xs - cx), a1 = atan2(-(ye - cy), xe - cx);
    if (a1 <= a0) a1 += 2 * M_PI;
    int n = 24;
    double px = cx + rx * cos(a0), py = cy - ry * sin(a0);
    for (int i = 1; i <= n; i++) {
        double a = a0 + (a1 - a0) * i / n, qx = cx + rx * cos(a), qy = cy - ry * sin(a);
        jgSeg((int)px, (int)py, (int)qx, (int)qy, p);
        px = qx;
        py = qy;
    }
    return TRUE;
}

static COLORREF jgSetPixel(void *dc, int x, int y, COLORREF c) {
    (void)dc;
    JG.h->cvFill(JG.cv, JGX(x), JGY(y), 1, 1, c & 0xFFFFFF);
    return c;
}

/* 글 */
static int jgLineH(void) { return JG.h->cvLineH(JG.cv, jgFontId()); }

static int jgTW(const wchar_t *s, int n) {
    wchar_t b[1024];
    if (n < 0) n = (int)wcslen(s);
    if (n > 1023) n = 1023;
    wcsncpy(b, s, (size_t)n);
    b[n] = 0;
    char *u = jpW2U(b);
    int w = u ? JG.h->cvTextW(JG.cv, u, jgFontId()) : 0;
    free(u);
    return w;
}

static BOOL jgGetTextExtentPoint32W(void *dc, const wchar_t *s, int n, SIZE *z) {
    (void)dc;
    z->cx = jgTW(s, n);
    z->cy = jgLineH() - 6;
    return TRUE;
}

static BOOL jgGetTextMetricsW(void *dc, TEXTMETRICW *tm) {
    (void)dc;
    memset(tm, 0, sizeof *tm);
    tm->tmHeight = jgLineH() - 6;
    tm->tmAscent = tm->tmHeight * 4 / 5;
    tm->tmDescent = tm->tmHeight - tm->tmAscent;
    tm->tmAveCharWidth = jgTW(L"x", 1);
    return TRUE;
}

/* cvText 의 y = 줄 위 (줄 높이 = 글자 + 6) */
static void jgOut(int x, int y, const wchar_t *s, int n) {
    wchar_t b[1024];
    if (n < 0) n = (int)wcslen(s);
    if (n > 1023) n = 1023;
    wcsncpy(b, s, (size_t)n);
    b[n] = 0;
    char *u = jpW2U(b);
    if (u) JG.h->cvText(JG.cv, JGX(x), JGY(y) - 3, u, JG.text, jgFontId());
    free(u);
}

static BOOL jgTextOutW(void *dc, int x, int y, const wchar_t *s, int n) {
    (void)dc;
    jgOut(x, y, s, n);
    return TRUE;
}

static int jgDrawTextW(void *dc, const wchar_t *s0, int n, RECT *r, unsigned fl) { /* DT_ 의 자주 쓰는 것 */
    (void)dc;
    if (!s0) return 0;
    if (n < 0) n = (int)wcslen(s0);
    wchar_t *s = (wchar_t *)malloc(((size_t)n * 4 + 1) * sizeof(wchar_t));
    if (!s) return 0;
    int k = 0;
    for (int i = 0; i < n; i++) {
        if (s0[i] == L'\t' && (fl & DT_EXPANDTABS)) {
            for (int q = 0; q < 4; q++) s[k++] = L' ';
        } else if (s0[i] == L'&' && !(fl & DT_NOPREFIX) && i + 1 < n && s0[i + 1] != L'&') continue;
        else s[k++] = s0[i];
    }
    s[k] = 0;
    int lh = jgLineH() - 6, W = (int)(r->right - r->left), Hh = (int)(r->bottom - r->top), y = (int)r->top, maxw = 0;
    if (fl & DT_SINGLELINE || !(fl & DT_WORDBREAK)) {
        for (wchar_t *q = s; *q; q++)
            if (*q == L'\n' || *q == L'\r') {
                if (fl & DT_SINGLELINE) *q = L' ';
            }
        int tw = jgTW(s, -1);
        if ((fl & DT_END_ELLIPSIS) && tw > W && W > 0) {
            int m = k;
            while (m > 0) {
                m--;
                s[m] = 0x2026;
                s[m + 1] = 0;
                if (jgTW(s, -1) <= W) break;
            }
            tw = jgTW(s, -1);
        }
        if (fl & DT_CALCRECT) {
            r->right = r->left + tw;
            r->bottom = r->top + lh;
            free(s);
            return lh;
        }
        int x = (int)r->left + (fl & DT_CENTER ? (W - tw) / 2 : fl & DT_RIGHT ? W - tw : 0);
        if (fl & DT_VCENTER) y = (int)r->top + (Hh - lh) / 2;
        else if (fl & DT_BOTTOM) y = (int)r->bottom - lh;
        jgOut(x, y, s, -1);
        free(s);
        return lh;
    }
    /* 여러 줄 · 낱말 단위 줄 바꿈 */
    wchar_t *p = s;
    int lines = 0;
    while (*p) {
        wchar_t *e = p, *best = NULL;
        while (*e && *e != L'\n') {
            wchar_t *sp = e;
            while (*sp && *sp != L' ' && *sp != L'\n') sp++;
            if (jgTW(p, (int)(sp - p)) > W && best) break;
            best = sp;
            e = *sp == L' ' ? sp + 1 : sp;
        }
        if (!best) {
            best = e;
            if (best == p && *best && *best != L'\n') best = p + 1;
        }
        int lw = jgTW(p, (int)(best - p));
        if (lw > maxw) maxw = lw;
        if (!(fl & DT_CALCRECT) && y + lh <= r->bottom + lh / 2) {
            int x = (int)r->left + (fl & DT_CENTER ? (W - lw) / 2 : fl & DT_RIGHT ? W - lw : 0);
            jgOut(x, y, p, (int)(best - p));
        }
        y += lh;
        lines++;
        p = best;
        while (*p == L' ') p++;
        if (*p == L'\n') p++;
    }
    if (fl & DT_CALCRECT) {
        r->right = r->left + maxw;
        r->bottom = r->top + lines * lh;
    }
    free(s);
    return lines * lh;
}

/* 자르기 · 영역 */
static HRGN jgCreateRectRgn(int l, int t, int r, int b) {
    static RECT R[16];
    static int k;
    RECT *q = &R[k++ & 15];
    q->left = l;
    q->top = t;
    q->right = r;
    q->bottom = b;
    return (HRGN)q;
}

static int jgSelectClipRgn(void *dc, HRGN g) {
    (void)dc;
    if (!g) JG.h->cvClip(JG.cv, 0, 0, -1, -1);
    else {
        RECT *q = (RECT *)g;
        JG.h->cvClip(JG.cv, JGX(q->left), JGY(q->top), (int)(q->right - q->left), (int)(q->bottom - q->top));
    }
    return 1;
}

static int jgIntersectClipRect(void *dc, int l, int t, int r, int b) {
    (void)dc;
    JG.h->cvClip(JG.cv, JGX(l), JGY(t), r - l, b - t);
    return 1;
}

/* 창: jgWin(번호) 만 · 그 밖의 창은 크기 0 */
static BOOL jgGetClientRect(void *w, RECT *r) {
    r->left = r->top = 0;
    r->right = r->bottom = 0;
    if (JG_T(w) == JGT_WIN) {
        r->right = JG.w;
        r->bottom = JG.ht;
    }
    return TRUE;
}

static BOOL jgInvalidateRect(void *w, const RECT *r, BOOL e) {
    (void)r;
    (void)e;
    if (JG_T(w) == JGT_WIN && JG.h) JG.h->cvRedraw((int)JG_V(w));
    return TRUE;
}

static short jgGetKeyState(int vk) {
    int m = JG.mods;
    return (short)((vk == VK_SHIFT && (m & JDH_MOD_SHIFT)) || (vk == VK_CONTROL && (m & JDH_MOD_CTRL)) ||
                           (vk == VK_MENU && (m & JDH_MOD_ALT))
                       ? -32768
                       : 0);
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
/* 이 뒤의 코드에서 GDI 이름 → jg* (Windows 에서도 같은 길) */
#define CreateSolidBrush jgCreateSolidBrush
#define CreateHatchBrush jgCreateHatchBrush
#define CreatePen jgCreatePen
#define GetStockObject jgGetStockObject
#define SetDCBrushColor jgSetDCBrushColor
#define SetDCPenColor jgSetDCPenColor
#define SetTextColor jgSetTextColor
#define SetBkMode jgSetBkMode
#define SetBkColor jgSetBkColor
#define DeleteObject jgDeleteObject
#define CreateFontW jgCreateFontW
#define SelectObject jgSelectObject
#define SetViewportOrgEx jgSetViewportOrgEx
#define MoveToEx jgMoveToEx
#define LineTo jgLineTo
#define Polyline jgPolyline
#define FillRect jgFillRect
#define FrameRect jgFrameRect
#define Rectangle jgRectangle
#define RoundRect jgRoundRect
#define Ellipse jgEllipse
#define Polygon jgPolygon
#define Arc jgArc
#define SetPixel jgSetPixel
#define GetTextExtentPoint32W jgGetTextExtentPoint32W
#define GetTextMetricsW jgGetTextMetricsW
#define TextOutW jgTextOutW
#define DrawTextW jgDrawTextW
#define CreateRectRgn jgCreateRectRgn
#define SelectClipRgn jgSelectClipRgn
#define IntersectClipRect jgIntersectClipRect
#define GetClientRect jgGetClientRect
#define InvalidateRect jgInvalidateRect
#define GetKeyState jgGetKeyState
#endif
