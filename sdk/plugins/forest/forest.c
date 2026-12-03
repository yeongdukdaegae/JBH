/* forest — JawBreaker Dev. 테마 모드 예제 (API 2 · jdh plugin build sdk/plugins/forest → jdh plugin pack sdk/plugins/forest)
 *   설정 창 「표시」 탭의 테마 줄에 「숲」 단추를 넣습니다 (짙은 초록 바탕 · 글자 색도 바꿈).
 *   고르면 dev-settings.txt 에 ptheme=숲 으로 기억 · 이 플러그인을 끄거나 안전 모드로 열면 원래 테마로 돌아갑니다.
 */
#include "jdh_plugin.h"
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (h->api < 2) return 0;   /* theme() 는 API 2 (0.9.3a) 부터 */
    JdhTheme t = {
        L"숲", 0,
        /* 화면: 편집기 바탕 · 도구 창 · 칸 · 나눔 줄 · 글자 · 흐린 글자 · 강조 글자 · 테두리 · 고른 줄 */
        { RGB(22, 30, 26), RGB(30, 40, 34), RGB(44, 58, 49), RGB(22, 30, 26), RGB(222, 232, 222), RGB(130, 152, 136), RGB(196, 230, 190), RGB(70, 96, 78), RGB(52, 72, 58) },
        /* 글자: 형식 · 오류 · 키워드 · 문자열 · 숫자 · 파랑 · 주황 · 로그 시각 · 주석 · 보통 글자 (JDH_NOCOLOR = 기본 테마 색) */
        { RGB(120, 220, 160), JDH_NOCOLOR, RGB(250, 140, 110), RGB(232, 210, 120), RGB(170, 200, 255), JDH_NOCOLOR, JDH_NOCOLOR, RGB(90, 112, 96), RGB(110, 138, 116), RGB(222, 232, 222) },
    };
    h->theme(&t);
    return 1;
}
