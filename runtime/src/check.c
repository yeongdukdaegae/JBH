/* check.c — 문법 · 형식 검사기
 *   사람이 다루기 쉽게 기능별 조각 (check 폴더의 c01 ~ c06) 으로 나눔 — 이 파일은 차례대로 포함만 함 (한 번역 단위 그대로 · 동작 같음)
 *   조각은 Makefile · jdh build exe · wasm build.sh 가 따로 컴파일하지 않음 (runtime/src 바로 아래 .c 만 컴파일)
 */
#include "check/c01_tables.c"   /* 이름 → 정보 · 내장 라이브러리 명령 표 · 공통 */
#include "check/c02_helpers.c"   /* 검사기 도우미 (함수 찾기 · 형식 맞추기 · 인자 · 색 · 별칭) */
#include "check/c03_expr.c"   /* 식 검사 (ex) */
#include "check/c04_call.c"   /* 도달 검사 · 라벨 · 명령 호출 검사 (call) */
#include "check/c05_stmt.c"   /* 문장 · 몸통 · 람다 검사 · jb_check */
#include "check/c06_program.c"   /* 프로그램 만들기 · 사용자 정의 타입 */
