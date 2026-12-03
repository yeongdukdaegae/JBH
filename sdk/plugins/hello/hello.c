/* hello — JawBreaker Dev. 플러그인 예제 (jdh plugin build sdk/plugins/hello)
 *   ☰ 메뉴 「인사 넣기」 (Ctrl+Shift+H) = 커서 자리에 print("hello"); · 자동완성 · 설명서 쪽 · 도구 창 하나 · 저장할 때 로그
 */
#include "jdh_plugin.h"
static const JdhHost *H;
static int saves;
static void sayHello(void *ud) { (void)ud; H->replace(L"print(\"hello\");"); H->status(L"hello 플러그인이 넣었습니다"); }
static void onEvent(int ev, const wchar_t *arg, void *ud) {
    (void)ud; wchar_t b[600];
    if (ev == JDH_EV_SAVE) { saves++; wsprintfW(b, L"[hello] 저장 %d: %s", saves, arg); H->log(b); }
    if (ev == JDH_EV_PROJECT) { wsprintfW(b, L"[hello] 프로젝트: %s", arg); H->log(b); }
}
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (h->api < 1) return 0;   /* API 1 기능만 씀 */
    H = h;
    h->command(L"인사 넣기 (hello)", L"Ctrl+Shift+H", sayHello, NULL);
    h->complete(L"jawbreaker", L"helloWorld", L"(예제)", L"print(\"hello world\");$0", L"hello 플러그인이 넣은 자동완성");
    h->doc(L"hello", L"// hello 플러그인 — 예제 설명서 쪽\n//   ☰ 「인사 넣기 (hello)」 · Ctrl+Shift+H\n");
    HWND p = h->panel(L"Hello", L"H");
    if (p) CreateWindowExW(0, L"STATIC", L"hello 플러그인의 도구 창입니다.", WS_CHILD | WS_VISIBLE, 12, 12, 220, 40, p, NULL, NULL, NULL);
    h->on(onEvent, NULL);
    h->log(L"[hello] 플러그인을 불러왔습니다");
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) {}
