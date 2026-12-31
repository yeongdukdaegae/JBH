/* 정식 개발 도구 (SDK) 로 이식할 때 채우는 판 — 「채울 곳」 마다 그 콘솔의 함수로 바꿈 (순서와 뜻은 README)
 *   SDK 의 이름과 함수는 비밀 유지 계약 (NDA) 대상이라 여기에는 적지 않음 · SDK 를 넣은 뒤의 소스는 공개하지 않음 */
#include "jb_console.h"
#include <string.h>
#undef fclose

/* 채울 곳 1: 켜기 — 게임 자료를 읽을 수 있게 하고, 네트워크를 쓰면 켬 */
void jbp_init(void) {}

void jbp_quit(void) {}

/* 채울 곳 2: 게임 묶음 (assets/game.jbp 를 콘솔 패키지의 자료로 넣은 자리) */
const char *jbp_game(void) { return "assets/game.jbp"; }

/* 채울 곳 3: 저장 — 사용자를 고르고 저장 공간을 연 경로 · 닫은 뒤 확정이 필요하면 save_done 에서 */
const char *jbp_save_dir(void) { return "save"; }

void jbp_save_done(void) {}

/* 채울 곳 4: 글꼴 — 콘솔에 든 글꼴의 내용 · NULL 이면 assets/fonts/default.ttf */
const unsigned char *jbp_font(size_t *n) {
    (void)n;
    return NULL;
}

/* 채울 곳 5: 콘솔의 언어 */
void jbp_lang(char *out, size_t n) { snprintf(out, n, "en"); }

/* 채울 곳 6: 게임이 쓸 수 있는 코어 수 */
int jbp_cores(void) { return 4; }

/* 채울 곳 7: 오류 창 */
void jbp_error(const char *title, const char *text) { fprintf(stderr, "[%s] %s\n", title, text); }
