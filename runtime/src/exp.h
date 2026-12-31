/* 시범적 기능 (0.a.0 = 0.10.0 부터) — 새 기능은 여기에 「라이브러리id.명령」 또는 「라이브러리id.*」 (그 라이브러리
 *   전체) 로 적고 나옴
 *   설정 「중요 설정」 의 「시범적 기능」 하나로 모두 켜고 끔 (저장 및 재시작) — Dev. · jdh 가 실행 · 검사 · 빌드에
 *     JDH_EXPERIMENTAL=0/1 을 넘김
 *   꺼져 있으면 검사 오류 (켜거나 그 줄을 지우라는 안내) · JDH_EXPERIMENTAL 이 없으면 (내보낸 EXE · HTML 게임) 막지
 *     않음 — 빌드할 때 이미 검사됨
 *   기능이 정식이 되면 이 목록에서 지움 · 설명서 (.jbl) · 자동완성에는 「시범적 기능」 딱지 (jbdev 가 이 목록을 읽어 붙임)
 *   JDH_EXP_MARK="lib.cmd,lib2.*" = 시험용으로 더 표시 (CI)
 *   헤더만 (런타임 · jbdev.c 가 같이 씀 · 다른 것에 기대지 않음) */
#ifndef JB_EXP_H
#define JB_EXP_H
#include <stdlib.h>
#include <string.h>

static const char *const JB_EXP_LIST[] = {
    /* 예: "SteamFunk.*", "jawbreaker.newThing", */
    "jook.groupizeObj", "jook.separateObj", "jook.isTouched", /* 0.9.6b */
    NULL};

static int jbExpMatch1(const char *pat, size_t pn, const char *lib, const char *cmd) {
    size_t ln = strlen(lib);
    if (pn <= ln + 1 || strncmp(pat, lib, ln) || pat[ln] != '.') return 0;
    const char *c = pat + ln + 1;
    size_t cn = pn - ln - 1;
    if (cn == 1 && *c == '*') return 1;
    return cmd && strlen(cmd) == cn && !strncmp(c, cmd, cn);
}

/* lib.cmd (cmd = NULL → 라이브러리 전체가 시범인지만) 가 시범적 기능이면 1 */
static int jbExpIs(const char *lib, const char *cmd) {
    if (!lib) return 0;
    for (int i = 0; JB_EXP_LIST[i]; i++)
        if (jbExpMatch1(JB_EXP_LIST[i], strlen(JB_EXP_LIST[i]), lib, cmd)) return 1;
    const char *m = getenv("JDH_EXP_MARK");
    while (m && *m) {
        const char *e = strchr(m, ',');
        size_t n = e ? (size_t)(e - m) : strlen(m);
        if (n && jbExpMatch1(m, n, lib, cmd)) return 1;
        m = e ? e + 1 : NULL;
    }
    return 0;
}

/* 막아야 하면 1 (JDH_EXPERIMENTAL=0 일 때만 · 없으면 막지 않음) */
static int jbExpBlocked(const char *lib, const char *cmd) {
    const char *v = getenv("JDH_EXPERIMENTAL");
    return v && *v == '0' && jbExpIs(lib, cmd);
}
#endif
