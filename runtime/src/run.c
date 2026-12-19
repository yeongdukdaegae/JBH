/* run.c — 실행기 (인터프리터)
 *   사람이 다루기 쉽게 기능별 조각 (run 폴더의 u01 ~ u07) 으로 나눔 — 이 파일은 차례대로 포함만 함 (한 번역 단위 그대로 · 동작 같음)
 *   조각은 Makefile · jdh build exe · wasm build.sh 가 따로 컴파일하지 않음 (runtime/src 바로 아래 .c 만 컴파일)
 */
#include "run/u01_core.c"   /* 실행 상태 · 차례 (GIL · FIFO · 코어 나누기) · 환경 · 값 */
#include "run/u02_ext.c"   /* 사용자 라이브러리 (JDH) C 구현 연결 · 호스트 함수 */
#include "run/u02m_matrix.c"   /* 행렬 연산 (+ - * ** @* ^ · revMatrix · determinant · 0.11.1) */
#include "run/u02n_num.c"   /* 복소수 comp · 무한 자릿수 int (jaw.setInfinite) · 0.11.1 */
#include "run/u03_eval.c"   /* 식 계산 (ev · ev_ref) */
#include "run/u04_exec.c"   /* 문장 실행 · 디버거 · 함수 부르기 (exec · seq · jdh_call) */
#include "run/u05_threads.c"   /* 실행 스레드 · run id · breakRun · deBug 항목 */
#include "run/u06_builtins.c"   /* jawbreaker · 리스트 명령 (파일 · 잠 · jaw_call) */
#include "run/u07_start.c"   /* 시작 · 사용자 정의 타입 기본값 */
