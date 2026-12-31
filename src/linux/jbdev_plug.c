/* JawBreaker Dev. 리눅스판 — 플러그인 (4단계)
 *   jbdev.c 가 #include 함 (같은 static 을 씀) · 헤더 = sdk/jdh_plugin.h (API II 에 덧붙인 cv* 로 Windows · 리눅스 같은 소스)
 *   폴더 = ~/.config/jdh/plugins (jdh plugin install 과 같은 곳)
 *     <id>/plugin.json + "so" (없으면 "dll" 의 .dll → .so) · 또는 낱개 *.so
 *   켜진 목록 = ~/.config/jdh/plugins.txt (한 줄에 id) — 설정 메뉴 「플러그인」 에서 켜고 끔 (다음에 열 때부터)
 *   지킴 (Windows 0.10.1 과 같음): 불러오는 중 · 그 뒤 플러그인 코드에서 멈추면 다음에 열 때 그 플러그인을 끔
 *   Win32 칸 (main · edit · panel · view · side · tabView …) 은 NULL — 플러그인은 cv* 로 그림 */
#include "jbdev_plug/p01_list.c" /* 플러그인 목록 · 켜기 · 알림 */
#include "jbdev_plug/p02_api.c" /* API: 글자 · 설정 · 실행 · 파일 */
#include "jbdev_plug/p03_view.c" /* API: 칸 보이기 · 프로그램 띄우기 */
#include "jbdev_plug/p04_draw.c" /* API: 그리기 (cv*) */
#include "jbdev_plug/p05_menu.c" /* 메뉴 · 입력 · 칸 그리기 · 플러그인 모두 켜기 */
