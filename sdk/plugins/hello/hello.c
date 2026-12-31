/* hello — JawBreaker Dev. 플러그인 예제 (jdh plugin build sdk/plugins/hello)
 *   ☰ 메뉴 「인사 넣기」 (Ctrl+Shift+H) = 커서 자리에 print("hello"); · 자동완성 · 설명서 쪽 · 도구 창 하나 · 저장할 때 로그
 *   보이는 글은 lang\<언어>.json 에 (h->tr · 코드에는 키만) — 예전 Dev. 에서는 키가 그대로 보임
 */
#include "jdh_plugin.h"
static const JdhHost *H;
static int saves;

static const wchar_t *T(const wchar_t *key) { return jdhTr(H, L"hello", key, key); }

static void sayHello(void *ud) {
    (void)ud;
    H->replace(L"print(\"hello\");");
    H->status(T(L"INSERTED"));
}

static void onEvent(int ev, const wchar_t *arg, void *ud) {
    (void)ud;
    wchar_t b[600];
    if (ev == JDH_EV_SAVE) {
        saves++;
        wsprintfW(b, T(L"LOG_SAVE"), saves, arg);
        H->log(b);
    }
    if (ev == JDH_EV_PROJECT) {
        wsprintfW(b, T(L"LOG_PROJECT"), arg);
        H->log(b);
    }
}

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (h->api < 1) return 0; /* API 1 기능만 씀 (+ 있으면 tr) */
    H = h;
    h->command(T(L"MENU"), L"Ctrl+Shift+H", sayHello, NULL);
    h->complete(L"jawbreaker", L"helloWorld", T(L"AC_DETAIL"), L"print(\"hello world\");$0", T(L"AC_DOC"));
    h->doc(L"hello", T(L"DOC"));
    HWND p = h->panel(L"Hello", L"H");
    if (p) CreateWindowExW(0, L"STATIC", T(L"PANEL"), WS_CHILD | WS_VISIBLE, 12, 12, 220, 40, p, NULL, NULL, NULL);
    h->on(onEvent, NULL);
    h->log(T(L"LOADED"));
    return 1;
}

JDH_PLUGIN void jdh_plugin_stop(void) {}
