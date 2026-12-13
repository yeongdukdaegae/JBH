/* boom — 시험용 플러그인: jdh_plugin_init 안에서 일부러 NULL 에 써서 Dev. 를 멈춤
 *   Dev. 의 멈춤 처리기가 plugins-crash.txt 에 boom 을 남기고 → 다음에 열 때 boom 을 끄는지 (tests/ci/dev/20-jbdev.ps1) */
#include "jdh_plugin.h"
static void crash(volatile int *p) { *p = 1; }
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    (void)h;
    crash((volatile int *)0);
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) {}
