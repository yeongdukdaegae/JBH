/* cvdemo — OS 공통 칸 (u* · cv*) 만 쓰는 예제 플러그인
 *   글 = UTF-8 (char *) · 색 = JdhColor · 창 = 번호 → 같은 소스가 Windows (cvdemo.dll) · 리눅스 (cvdemo.so) Dev. 에서
 *     똑같이 돎 (wchar_t 를 쓰지 않음)
 *   jdh plugin build sdk/plugins/cvdemo            (지금 OS 용)
 *   jdh plugin build sdk/plugins/cvdemo --all      (Windows + 리눅스 둘 다 · zig)
 *   도구 창 (cvPanel): 누른 횟수 · 친 글 (한글 · 이모지) · 사이드바 (cvSide): 지금 파일 · 탭 (cvTab): 마우스를
 *     따라가는 격자 */
#include "jdh_plugin.h"
static const JdhHost *H;
static int PANEL, SIDE, TAB, clicks, hx = -1, hy = -1;
static char typed[256];

static const char *T(const char *k) { return jdhTrU(H, "cvdemo", k); }

/* 마지막 글자 하나 (UTF-8) 지우기 */
static size_t u8back(const char *s, size_t n) {
    if (!n) return 0;
    n--;
    while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    return n;
}

static void drawPanel(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud;
    (void)h;
    char b[400];
    int lh = H->cvLineH(cv, JDH_F_UI), y = 10;
    H->cvText(cv, 12, y, T("HINT"), H->color(JDH_C_DIM), JDH_F_UI);
    y += lh + 6;
    H->cvFill(cv, 12, y, w - 24, 40, H->color(JDH_C_PANEL2));
    H->cvFrame(cv, 12, y, w - 24, 40, H->color(JDH_C_LINE));
    snprintf(b, sizeof b, T("CLICKS"), clicks);
    H->cvText(cv, 22, y + (40 - lh) / 2, b, H->color(JDH_C_TEXT), JDH_F_BOLD);
    y += 52;
    snprintf(b, sizeof b, T("TYPED"), typed);
    H->cvText(cv, 12, y, b, H->color(JDH_C_STRING), JDH_F_CODE);
}

static int inPanel(const JdhInput *in, void *ud) {
    (void)ud;
    size_t n = strlen(typed);
    if (in->kind == JDH_IN_DOWN && in->button == 1) {
        clicks++;
        return 1;
    }
    if (in->kind == JDH_IN_CHAR && in->text) {
        size_t k = strlen(in->text);
        if (n + k < sizeof typed) {
            memcpy(typed + n, in->text, k + 1);
        }
        return 1;
    }
    if (in->kind == JDH_IN_KEY && in->key == JDH_K_BACK && n) {
        typed[u8back(typed, n)] = 0;
        return 1;
    }
    return 0;
}

static void drawSide(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud;
    (void)w;
    (void)h;
    const char *f = H->uFile();
    H->cvText(cv, 12, 10, f && *f ? f : T("NOFILE"), H->color(JDH_C_TEXT), JDH_F_UI);
}

static void drawTab(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud;
    const int s = 40;
    for (int y = 0; y < h; y += s)
        for (int x = 0; x < w; x += s) {
            int on = hx >= x && hx < x + s && hy >= y && hy < y + s;
            H->cvFill(cv, x + 1, y + 1, s - 2, s - 2,
                      on ? H->color(JDH_C_ACCENT2) : H->color(((x + y) / s) % 2 ? JDH_C_PANEL : JDH_C_BG));
        }
    H->cvLine(cv, 0, 0, w - 1, h - 1, H->color(JDH_C_KEYWORD));
    H->cvLine(cv, 0, h - 1, w - 1, 0, H->color(JDH_C_TYPE));
}

static int inTab(const JdhInput *in, void *ud) {
    (void)ud;
    if (in->kind == JDH_IN_MOVE) {
        hx = in->x;
        hy = in->y;
        return 1;
    }
    if (in->kind == JDH_IN_LEAVE) {
        hx = hy = -1;
        return 1;
    }
    return 0;
}

static void openTab(void *ud) {
    (void)ud;
    H->cvShow(TAB, 1);
}

static void hello(void *ud) {
    (void)ud;
    H->uReplace("print(\"안녕 cv 👋\");");
}

static void onEvent(int ev, const char *arg, void *ud) {
    (void)arg;
    (void)ud;
    if (ev == JDH_EV_TAB) H->cvRedraw(SIDE);
}

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    H = h;
    if (!JDH_HAS_PORTABLE(h)) return 0; /* 예전 Dev. (0.10.0 이하) 에서는 불러오지 않음 */
    PANEL = h->cvPanel(T("PANEL"), "C", drawPanel, inPanel, NULL);
    SIDE = h->cvSide(T("SIDE"), "F", drawSide, NULL, NULL);
    TAB = h->cvTab(T("TAB"), drawTab, inTab, NULL);
    h->uCommand(T("MENU_TAB"), "Ctrl+Alt+G", openTab, NULL);
    h->uCommand(T("MENU_INS"), "Ctrl+Alt+H", hello, NULL);
    h->uButton("#", T("BUTTON"), openTab, NULL);
    h->uComplete("jawbreaker", "cvHello", T("AC_DETAIL"), "print(\"cv\");$0", T("AC_DOC"));
    h->uDoc("cvdemo", T("DOC"));
    h->uOn(onEvent, NULL);
    h->uLog(T("LOADED"));
    return 1;
}

JDH_PLUGIN void jdh_plugin_stop(void) {}
