/* forest — JawBreaker Dev. 테마 모드 예제 (API 2 · OS 공통 · jdh plugin build sdk/plugins/forest --all → jdh plugin
 *   pack sdk/plugins/forest)
 *   설정 창 「표시」 탭 (리눅스 Dev. = 보기 메뉴) 의 테마 줄에 「숲」 을 넣습니다 (짙은 초록 바탕 · 글자 색도 바꿈).
 *   고르면 dev-settings.txt 에 ptheme=숲 으로 기억 · 이 플러그인을 끄거나 안전 모드로 열면 원래 테마로 돌아갑니다.
 *   0.10.1 부터 OS 공통 칸 (uTheme · UTF-8) 으로 — 같은 소스가 Windows · 리눅스 Dev. 에서 돎 · 예전 Windows Dev.
 *     에서는 theme() 로
 */
#include "jdh_plugin.h"
/* 화면: 편집기 바탕 · 도구 창 · 칸 · 나눔 줄 · 글자 · 흐린 글자 · 강조 글자 · 테두리 · 고른 줄 */
static const JdhColor UI[9] = {RGB(22, 30, 26),    RGB(30, 40, 34),    RGB(44, 58, 49),
                               RGB(22, 30, 26),    RGB(222, 232, 222), RGB(130, 152, 136),
                               RGB(196, 230, 190), RGB(70, 96, 78),    RGB(52, 72, 58)};
/* 글자: 형식 · 오류 · 키워드 · 문자열 · 숫자 · 파랑 · 주황 · 로그 시각 · 주석 · 보통 글자 (JDH_NOCOLOR = 기본 테마 색) */
static const JdhColor SYN[10] = {RGB(120, 220, 160), JDH_NOCOLOR,       RGB(250, 140, 110), RGB(232, 210, 120),
                                 RGB(170, 200, 255), JDH_NOCOLOR,       JDH_NOCOLOR,        RGB(90, 112, 96),
                                 RGB(110, 138, 116), RGB(222, 232, 222)};

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (h->api < 2) return 0; /* theme 는 API 2 부터 */
    if (JDH_HAS_PORTABLE(h)) {
        h->uTheme("숲", 0, UI, SYN);
        return 1;
    } /* OS 공통 */
#ifdef _WIN32
    JdhTheme t;
    memset(&t, 0, sizeof t);
    t.name = L"숲";
    t.light = 0;
    memcpy(t.ui, UI, sizeof UI);
    memcpy(t.syn, SYN, sizeof SYN);
    h->theme(&t); /* 예전 Windows Dev. (0.9.3 ~ 0.10.0) */
    return 1;
#else
    return 0;
#endif
}
