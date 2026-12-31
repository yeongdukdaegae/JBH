/* Python 하위 언어 (조기 지원) — Use python call py;  ·  Use python "lib/x.py" call al;
 *   EXE = CPython 을 실행 파일과 같은 프로세스 안에서 돌림 (DLL 을 동적으로 불러옴 · 헤더 · 가져오기 라이브러리 없이
 *     함수 몇 개만)
 *   HTML · APK (wasm) = HTML 안에 넣은 Pyodide (wasm/jbw/ 의 py_boot · py_op · py_put) — 도우미 코드 · 꼬리표는 같음
 *   · import jb = read_text · read_bytes (프로젝트 파일) · log · call ("별칭.함수" = Use 한 .jbl 의 함수)
 *   · lib/site/ = sys.path 폴더 (pip install --target lib/site · EXE = <이름>_data/site 에 풂 · wasm = Pyodide 의 /jb/site)
 *   · .py 파일 맨 위 단계의 def (이름이 _ 로 시작하지 않는 것) = 명령어 → 사용자 라이브러리 표 (JdhLib) 를 그때
 *     만들어 검사 · 호출이 같은 길을 탐
 *   · 형식 힌트: 매개변수 int · float · str · bool = 그 형식 (검사) · 그 밖 / 없음 = 아무 값 (실행 때 JSON 으로)
 *                돌려주는 값 -> int · float · str · bool · list / dict / tuple (compound) · None (값 없음) · 없음 /
 *                  그 밖 = 아무 값
 *   · 값 주고받기 = 꼬리표 붙은 글자 (i 정수 · f 실수 · s 글자 · b 0/1 · n None · j JSON · d 바이트 16진수 · e 오류)
 *   · 파이썬 찾는 곳: JDH_PYHOME (jdh run = SDK 의 python) → <EXE 이름>_data/python (EXE 안에 묶인 것을 처음 실행 때
 *     풂) → 실행 파일 옆 python/
 *     리눅스 · 맥: 같은 차례 (폴더 짜임 = tools/pybundle.py) → 없으면 그 PC 에 깔린 libpython3 · JDH_PYLIB = 직접 고른 것
 *   · JB 의 GIL 을 쥔 채로 부름 (C 하위 언어와 같음) · 파이썬 GIL 은 부를 때만 쥠 */
#include "py/y1_defs.c" /* 함수 정의 훑기 · 라이브러리 찾기 */
#ifdef JB_WASM
/* ── HTML · APK: HTML 안의 Pyodide (wasm/jbw/) ── */
#define PYIMPORT(n) __attribute__((import_module("jbw"), import_name(n)))
PYIMPORT("py_boot") int jbw_py_boot(const char *helper); /* 0 = 이 HTML 에 Pyodide 가 없음 */
/* → jbw_alloc 한 꼬리표 글자 */
PYIMPORT("py_op") char *jbw_py_op(const char *op, const char *a, const char *b, const char *c);
PYIMPORT("py_put") void jbw_py_put(const char *path, const unsigned char *b, int n); /* Pyodide 의 파일 (lib/site) */

static char *pyOp(const char *op, const char *a, const char *b, const char *c) {
    return jbw_py_op(op, a ? a : "", b ? b : "", c ? c : "");
}

static void pyFail(const char *t) { jb_fail("", 0, "Python: %s", t); }

static int backendBoot(char **why) {
    if (jbw_py_boot(HELPER)) return 1;
    *why =
        jb_strdup("이 HTML 에는 파이썬 (Pyodide) 이 들어 있지 않습니다 — jdh build html (또는 apk) 로 다시 만듭니다");
    return 0;
}

static char *siteDir(void) {
    int any = 0;
    for (int i = 0; i < P.nfiles; i++) {
        const char *p = P.files[i].path;
        if (strncmp(p, "lib/site/", 9)) continue;
        size_t n;
        const unsigned char *b = proj_bytes(p, &n);
        if (!b) continue;
        char *f = jb_fmt("/jb/site/%s", p + 9);
        jbw_py_put(f, b, (int)n);
        free(f);
        any = 1;
    }
    return any ? jb_strdup("/jb/site") : NULL;
}

/* jb.read_bytes (wasm/jbw/ 의 _host) — 프로젝트 파일 · 없으면 *len = -1 */
__attribute__((export_name("jbw_py_read"))) const unsigned char *jbw_py_read(const char *path, int *len) {
    size_t n = 0;
    const unsigned char *b = proj_bytes(path, &n);
    *len = b ? (int)n : -1;
    return b;
}
#else
#include "py/y2_backend.c" /* 파이썬 찾기 · 풀기 · 켜기 */
#endif
#include "py/y3_call.c" /* 부르기 · 값 바꾸기 */
