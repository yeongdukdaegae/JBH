/* cvdemo — 어디서나 그리기 (cv*) 예제 플러그인 (0.10.1)
 *   창 핸들 없이 Dev. 가 만든 창에 그림 → 같은 소스가 Windows (cvdemo.dll) · 리눅스 (cvdemo.so) Dev. 에서 돎
 *   jdh plugin build sdk/plugins/cvdemo            (지금 OS 용)
 *   jdh plugin build sdk/plugins/cvdemo --all      (Windows + 리눅스 둘 다 · zig)
 *   도구 창 (cvPanel): 누른 횟수 · 친 글 · 사이드바 (cvSide): 지금 파일 · 탭 (cvTab): 마우스를 따라가는 격자 */
#include "jdh_plugin.h"
#include <wchar.h>
static const JdhHost *H;
static int PANEL, SIDE, TAB, clicks, hx = -1, hy = -1;
static wchar_t typed[64];
static const wchar_t *T(const wchar_t *k) { return jdhTr(H, L"cvdemo", k, k); }
static void drawPanel(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud; (void)h; wchar_t b[160]; int lh = H->cvLineH(cv, JDH_F_UI), y = 10;
    H->cvText(cv, 12, y, T(L"HINT"), H->color(JDH_C_DIM), JDH_F_UI); y += lh + 6;
    H->cvFill(cv, 12, y, w - 24, 40, H->color(JDH_C_PANEL2)); H->cvFrame(cv, 12, y, w - 24, 40, H->color(JDH_C_LINE));
    swprintf(b, 160, T(L"CLICKS"), clicks); H->cvText(cv, 22, y + (40 - lh) / 2, b, H->color(JDH_C_TEXT), JDH_F_BOLD); y += 52;
    swprintf(b, 160, T(L"TYPED"), typed); H->cvText(cv, 12, y, b, H->color(JDH_C_STRING), JDH_F_CODE);
}
static int inPanel(const JdhInput *in, void *ud) {
    (void)ud; size_t n = wcslen(typed);
    if (in->kind == JDH_IN_DOWN && in->button == 1) { clicks++; return 1; }
    if (in->kind == JDH_IN_CHAR && in->text) { for (const wchar_t *q = in->text; *q && n < 63; q++) typed[n++] = *q; typed[n] = 0; return 1; }
    if (in->kind == JDH_IN_KEY && in->key == JDH_K_BACK && n) { typed[n - 1] = 0; return 1; }
    return 0;
}
static void drawSide(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud; (void)w; (void)h; const wchar_t *f = H->file();
    H->cvText(cv, 12, 10, f && *f ? f : T(L"NOFILE"), H->color(JDH_C_TEXT), JDH_F_UI);
}
static void drawTab(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud; const int s = 40;
    for (int y = 0; y < h; y += s) for (int x = 0; x < w; x += s) {
        int on = hx >= x && hx < x + s && hy >= y && hy < y + s;
        H->cvFill(cv, x + 1, y + 1, s - 2, s - 2, on ? H->color(JDH_C_ACCENT2) : H->color(((x + y) / s) % 2 ? JDH_C_PANEL : JDH_C_BG));
    }
    H->cvLine(cv, 0, 0, w - 1, h - 1, H->color(JDH_C_KEYWORD)); H->cvLine(cv, 0, h - 1, w - 1, 0, H->color(JDH_C_TYPE));
}
static int inTab(const JdhInput *in, void *ud) {
    (void)ud; if (in->kind == JDH_IN_MOVE) { hx = in->x; hy = in->y; return 1; } if (in->kind == JDH_IN_LEAVE) { hx = hy = -1; return 1; } return 0;
}
static void openTab(void *ud) { (void)ud; H->cvShow(TAB, 1); }
static void hello(void *ud) { (void)ud; H->replace(L"print(\"hello cv\");"); }
static void onEvent(int ev, const wchar_t *arg, void *ud) { (void)arg; (void)ud; if (ev == JDH_EV_TAB) H->cvRedraw(SIDE); }
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    H = h;
    if (!JDH_HAS_CANVAS(h)) { h->log(T(L"NOCANVAS")); return 0; }
    PANEL = h->cvPanel(T(L"PANEL"), L"C", drawPanel, inPanel, NULL);
    SIDE = h->cvSide(T(L"SIDE"), L"F", drawSide, NULL, NULL);
    TAB = h->cvTab(T(L"TAB"), drawTab, inTab, NULL);
    h->command(T(L"MENU_TAB"), L"Ctrl+Alt+G", openTab, NULL);
    h->command(T(L"MENU_INS"), L"Ctrl+Alt+H", hello, NULL);
    h->button(L"#", T(L"BUTTON"), openTab, NULL);
    h->complete(L"jawbreaker", L"cvHello", T(L"AC_DETAIL"), L"print(\"cv\");$0", T(L"AC_DOC"));
    h->doc(L"cvdemo", T(L"DOC"));
    h->on(onEvent, NULL);
    h->log(T(L"LOADED"));
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) {}
