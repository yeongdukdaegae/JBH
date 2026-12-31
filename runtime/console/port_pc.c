/* 참고 판 (리눅스 · 맥) — 콘솔 층만 쓴 게임이 도는지 먼저 확인. 콘솔에 없는 것은 여기서도 없음 */
#include "jb_console.h"
#include <string.h>
#include <sys/stat.h>
#undef fclose
static char GAME[1024] = "assets/game.jbp", SAVE[1024] = "save";

void jbp_init(void) {
    const char *g = getenv("JBP_GAME"), *s = getenv("JBP_SAVE");
    if (g && *g) snprintf(GAME, sizeof GAME, "%s", g);
    if (s && *s) snprintf(SAVE, sizeof SAVE, "%s", s);
}

void jbp_quit(void) {}

const char *jbp_game(void) { return GAME; }

const char *jbp_save_dir(void) { return SAVE; }

void jbp_save_done(void) {}

const unsigned char *jbp_font(size_t *n) {
    (void)n;
    return NULL;
}

void jbp_lang(char *out, size_t n) {
    const char *l = getenv("LANG");
    snprintf(out, n, "%s", l && *l ? l : "en");
}

int jbp_cores(void) {
    long c = sysconf(_SC_NPROCESSORS_ONLN);
    return c < 1 ? 1 : (int)c;
}

void jbp_error(const char *title, const char *text) { fprintf(stderr, "[%s] %s\n", title, text); }
