/* JawBreaker Dev. 리눅스판 — 1단계 뼈대
 *   X11 직접 (Xlib + MIT-SHM) · 툴킷 없음 · 글꼴 = stb_truetype (mmap) · 코드 칸 = gap buffer
 *   가만히 있으면 잠 (select) · 바뀐 사각형만 화면에 올림
 *   쓰는 법: jbdev [파일.jb | 프로젝트 폴더]      jbdev --selftest [파일]  (그리기 시간 · 메모리를 찍고 끝)
 *   빌드: cc -O2 -o jbdev src/linux/jbdev.c -Iruntime/vendor -lX11 -lXext -lm */
#include "jbdev/l01_font.c" /* 도구 · 화면 버퍼 · 글꼴 */
#include "jbdev/l02_buffer.c" /* 글 버퍼 · 저장 · 테마 · 색 정하기 */
#include "jbdev/l03_code.c" /* 코드 줄 그리기 · 커서 · 열린 파일 */
#include "jbdev/l04_paint.c" /* 로그 · 탐색기 · 탭 · 상태 줄 그리기 */
#include "jbdev/l05_run.c" /* 실행 · 디버거 · 문법 검사 */
#include "jbdev/l06_autocomplete.c" /* 자동완성 */
#include "jbdev/l07_menu.c" /* 메뉴 · 입력 창 */
#include "jbdev/l08_edit.c" /* 편집 명령 · 찾기 */
#include "jbdev/l09_command.c" /* 명령 · 설정 파일 · 프로젝트 */
#include "jbdev/l10_keys.c" /* 선택 · 클립보드 · 키보드 */
#include "jbdev/l11_main.c" /* 마우스 · 창 이벤트 · main */
