/* 닌텐도 스위치 홈브루 (.nro) — devkitPro · libnx (jdh build switch)
 *   게임 묶음 = romfs:/game.jbp · 저장 = sdmc:/switch/<게임>_data · 글꼴 = 콘솔에 든 글꼴 */
#include <switch.h>
#include <sys/stat.h>
#include <string.h>
#include "jb_console.h"
#undef fclose

static char SAVE[512];
static int SOCK, PLON;

void jbp_init(void) {
    romfsInit();
    SOCK = R_SUCCEEDED(socketInitializeDefault());
    PLON = R_SUCCEEDED(plInitialize(PlServiceType_User));
#ifdef JB_NXLINK
    if (SOCK) nxlinkStdio(); /* 개발: 로그를 PC 의 nxlink 로 */
#endif
    char nm[256] = "game";
    FILE *f = fopen("romfs:/name.txt", "rb");
    if (f) {
        size_t n = fread(nm, 1, sizeof nm - 1, f);
        nm[n] = 0;
        nm[strcspn(nm, "\r\n")] = 0;
        fclose(f);
    }
    mkdir("sdmc:/switch", 0777);
    snprintf(SAVE, sizeof SAVE, "sdmc:/switch/%s_data", nm);
}

void jbp_quit(void) {
    if (PLON) plExit();
    if (SOCK) socketExit();
    romfsExit();
    PLON = SOCK = 0;
}

const char *jbp_game(void) { return "romfs:/game.jbp"; }

const char *jbp_save_dir(void) { return SAVE; }

void jbp_save_done(void) {} /* SD 카드는 바로 남음 */

void jbp_lang(char *out, size_t n) {
    u64 code = 0;
    char b[9] = "en";
    if (R_SUCCEEDED(setInitialize())) {
        if (R_SUCCEEDED(setGetSystemLanguage(&code)) && code) {
            memcpy(b, &code, 8);
            b[8] = 0;
        }
        setExit();
    }
    snprintf(out, n, "%s", !strcmp(b, "zh-Hans") ? "zh-CN" : !strcmp(b, "zh-Hant") ? "zh-TW" : b);
}

/* 한글이 있으면 한국어 글꼴 (라틴 글자도 들어 있음) · 중국어 · 일본어는 그 언어의 것 */
const unsigned char *jbp_font(size_t *n) {
    char l[16];
    jbp_lang(l, sizeof l);
    PlFontData d;
    PlSharedFontType t = !strcmp(l, "ja")      ? PlSharedFontType_Standard
                         : !strcmp(l, "zh-CN") ? PlSharedFontType_ChineseSimplified
                         : !strcmp(l, "zh-TW") ? PlSharedFontType_ChineseTraditional
                                               : PlSharedFontType_KO;
    if (!PLON || R_FAILED(plGetSharedFontByType(&d, t))) return NULL;
    *n = d.size;
    return (const unsigned char *)d.address;
}

int jbp_cores(void) { return 3; } /* 4개 가운데 하나는 시스템 */

void jbp_error(const char *title, const char *text) {
    ErrorApplicationConfig c;
    char head[128];
    snprintf(head, sizeof head, "%s", title);
    if (R_SUCCEEDED(errorApplicationCreate(&c, head, text))) {
        errorApplicationSetNumber(&c, 1);
        errorApplicationShow(&c);
    }
}
