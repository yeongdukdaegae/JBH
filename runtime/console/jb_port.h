/* 콘솔 이식 자리 — 콘솔마다 다른 것만 모음 (엔진은 이 함수들만 부름)
 *   port_switch.c   닌텐도 스위치 홈브루 (devkitPro · libnx)       — jdh build switch
 *   port_template.c 정식 개발 도구 (SDK) 를 받은 뒤 채우는 빈 판    — jdh build port
 *   port_pc.c       리눅스 · 맥에서 도는 참고 판 (이식 묶음이 맞는지 먼저 확인)
 *   화면 · 소리 · 게임패드는 SDL2 — 콘솔용 SDL2 는 그 콘솔의 개발자로 승인받은 뒤 받음 (README 참고) */
#ifndef JB_PORT_H
#define JB_PORT_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void jbp_init(void);                       /* main 의 처음 — 자료 · 네트워크 · 전원 정책 등 콘솔 기능 켜기 */
void jbp_quit(void);                       /* 끝나기 바로 전 */
const char *jbp_game(void);                /* 게임 묶음 game.jbp 의 경로 */
const char *jbp_save_dir(void);            /* 저장 폴더 (쓸 수 있는 곳 · 끝의 / 없이) */
void jbp_save_done(void);                  /* 저장 파일을 닫은 뒤마다 — 저장을 확정 (commit) 해야 하는 콘솔에서 */
const unsigned char *jbp_font(size_t *n);  /* 기본 글꼴 (ttf · otf 내용) · 없으면 NULL → 게임 묶음 옆의 fonts/default.ttf */
void jbp_lang(char *out, size_t n);        /* 콘솔의 언어 "ko" "en" "ja" "zh-CN" … */
int jbp_cores(void);                       /* 게임이 쓸 수 있는 CPU 코어 수 */
void jbp_error(const char *title, const char *text);   /* 게임이 오류로 멈출 때 보이는 창 (UTF-8) */
void jbp_exit(int code) __attribute__((noreturn));     /* port_common.c — jbp_quit 을 부르고 끝냄 */
#ifdef __cplusplus
}
#endif
#endif
