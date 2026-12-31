/* jdh — JawBreaker Development Helper 명령
 *   라이브러리 틀 만들기 · 검사 · 굽기(.jbx) · 프로젝트에 적용
 *   라이브러리는 C 로 한 번만 씀 — jdh lib build 가 웹용(WebAssembly)으로 컴파일해 C 소스와 함께 .jbx 에 담음
 *   .jbx: "JBLX" u32 개수 · (u32 경로 길이 · 경로 · u32 크기 · 내용)…   (모두 little-endian)
 *         jdl.json (선언) · lib.wasm (웹용) · native/… (C 소스 · EXE 용) · doc/… (설명서 · 폴더의 lore.md 는 doc/lore.md 로)
 */
#include "jdh/j01_util.c" /* 작은 도구 · JSON 읽기 */
#include "jdh/j02_lib.c" /* 라이브러리 검사 · C → WebAssembly */
#include "jdh/j03_new.c" /* .jbx 쓰기와 읽기 · jdh new · jdh lib */
#include "jdh/j04_scan.c" /* 프로젝트 훑기 · 이름 · 파일 복사 */
#include "jdh/j05_sublang.c" /* C · C++ · C# 하위 언어 컴파일 · 확장 표 */
#include "jdh/j06_target.c" /* 대상 고르기 · 컴파일한 함수 · 아이콘 */
#include "jdh/j07_mac.c" /* 맥 묶음 (.app) */
#include "jdh/j08_exe.c" /* jdh build exe · jdh run */
#include "jdh/j09_check.c" /* 다른 언어 파일의 문법 검사 (jdh check) */
#include "jdh/j10_html.c" /* jdh build html · SHA-256 */
#include "jdh/j11_download.c" /* 내려받기 · 받은 파일 확인 */
#include "jdh/j12_apk.c" /* APK: 쓰는 기능 훑기 · 바이너리 manifest */
#include "jdh/j13_crypto.c" /* AAB manifest · zip · DER · RSA */
#include "jdh/j14_apksign.c" /* APK · AAB 서명 · jdh build apk */
#include "jdh/j15_update.c" /* 업데이트 묶음 · jdh update */
#include "jdh/j16_port.c" /* jdh port (공유기 포트 · 방화벽) */
#include "jdh/j17_plugin.c" /* jdh plugin · jdh safe */
#include "jdh/j18_usage.c" /* 도움말 · PortBreaker.exe */
#include "jdh/j19_lock.c" /* jdh lock · jdh verify */
#include "jdh/j20_main.c" /* 콘솔 게임기 변환 · main */
