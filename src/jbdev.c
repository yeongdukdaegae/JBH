/* jbdev — JawBreaker Dev. (Windows 네이티브 에디터 · C / Win32 · HTML 을 쓰지 않음)
 *   화면: 위 = 단추 줄 · 왼쪽 = 프로젝트 탐색기 (폴더 · 파일) · 가운데 = 코드 칸 (색칠) · 아래 = 로그 칸
 *   프로젝트 = 디스크의 폴더 (project.jbs 가 있는 곳) — 파일을 바로 열고 저장함 (브라우저 저장 공간 없음)
 *   ▶ 실행 (F5) = 저장한 뒤 그 프로젝트의 run.bat (없으면 jdh run) — 출력 (print · 오류) 은 로그 칸에 · ■ 정지 = 그
 *     프로그램을 끔 (자식까지)
 *   EXE 만들기 = jdh build exe · 새 프로젝트 = jdh new project
 *   화면 글자는 5개 언어 (ko · en · ja · zh-CN · zh-TW · Windows 표시 언어를 따름)
 *   열기 전에 새 버전이 있는지 확인 (jdh update --check · 5초 한도) → 있으면 "업데이트하시겠습니까?" 를 물음.
 *     업데이트 = jdh update --progress 를 창 없이 돌리며 진행 막대를 보임 (updWindow) · 이 버전 건너뛰기 = 그 버전은
 *       다시 묻지 않음 · 나중에 = 다음에 다시 물음 · JDH_NO_UPDATE=1 이면 확인하지 않음.
 *   jbdev.exe [프로젝트 폴더] — 그 프로젝트를 엶 (없으면 지난번 프로젝트)
 *   jbdev.exe --selftest <프로젝트> <결과 이름> — 시험용: 열고 · 실행하고 · 끝나면 로그 (<결과>.log) 와 창 그림
 *     (<결과>.bmp) 을 남기고 닫힘
 */
#include "jbdev/d01_state.c" /* 파일 도구 · 버전 확인 · 화면 글자 · 상태 */
#include "jbdev/d02_theme.c" /* 모양 (색 · 그리기 도구 · 설정 파일 · 로그 칸) */
#include "jbdev/d03_file.c" /* 파일 읽기 · 쓰기 (UTF-8 ↔ 글자) */
#include "jbdev/d04_color.c" /* 코드 색칠 (JB · 다른 언어 · JSON) */
#include "jbdev/d05_media.c" /* 그림 · 소리 보기 탭 */
#include "jbdev/d06_docs.c" /* 탭 · 열기 · 저장 · 자동 저장 · 음악 · 프로젝트 아이콘 */
#include "jbdev/d07_tree.c" /* 탐색기 (목록 · 프로젝트 열기) */
#include "jbdev/d08_dialogs.c" /* 단추 · 메뉴 · 작은 창 · 새 파일 · 이름 바꾸기 · 지우기 */
#include "jbdev/d09_find.c" /* 찾기 · 바꾸기 */
#include "jbdev/d10_autocomplete.c" /* 자동완성 */
#include "jbdev/d11_tabs_tree.c" /* 탭 · 상태 줄 · 줄 번호 · 탐색기 줄 그리기와 마우스 */
#include "jbdev/d12_lint.c" /* 실시간 문법 검사 */
#include "jbdev/d13_run_debug.c" /* 실행 · 디버거 */
#include "jbdev/d14_plugin_apply.c" /* 설정의 플러그인 적용 화면 */
#include "jbdev/d15_settings.c" /* 설정 창 */
#include "jbdev/d16_port_apk.c" /* 포트 열기 창 · APK 변환 창 · 정지 · 콘솔 메뉴 */
#include "jbdev/d17_welcome.c" /* 창 배치 · 최근 프로젝트 · 시작 창 */
#include "jbdev/d18_plugins.c" /* 플러그인 읽기 · 켜기 · 알림 */
#include "jbdev/d19_plugin_api.c" /* 플러그인 API 2 · 안전 모드 */
#include "jbdev/d20_plugin_view.c" /* 플러그인 API: 글자 · 칸 (cv*) 그리기 */
#include "jbdev/d21_plugin_proc.c" /* 플러그인 API: 프로그램 띄우기 · 플러그인 모두 켜기 / 끄기 */
#include "jbdev/d22_update.c" /* 업데이트 창 · 복구 */
#include "jbdev/d23_shots.c" /* 창 그림 찍기 (시험) */
#include "jbdev/d24_selftest.c" /* 자체 시험 (--selftest · --memtest) */
#include "jbdev/d25_menubar.c" /* 메뉴 막대 · 편집 명령 · 글자 크기 · 끌어다 놓기 */
#include "jbdev/d26_wndproc.c" /* 주 창의 메시지 처리 */
#include "jbdev/d27_main.c" /* 창 만들기 · 메시지 고리 · 아이콘 등록 · WinMain */
