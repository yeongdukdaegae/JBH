/* jdh.h — JawBreaker 사용자 라이브러리 (C 로 한 번만 작성)
 *
 *   같은 C 파일이 두 곳에서 쓰입니다.
 *     · 웹 (JawBreaker Dev. 실행 · HTML · APK): jdh lib build 가 WebAssembly 로 컴파일 — 엔진과 같은 스레드에서 실행
 *       (엔진 1.8 부터 · 격리 없음)
 *     · EXE: 실행기와 함께 컴파일
 *
 *   명령어:  JDH_COMMAND(add, int n) { total += n; }            코드에서  별칭.add(3);
 *            JDH_COMMAND(reset, void) { total = 0; }             인자가 없으면 void
 *   값:      JDH_VALUE(int, total) { return total; }             코드에서  별칭.total
 *   값을 돌려주는 명령어 (엔진 1.8 · 선언에 "returns": "int" 꼴):
 *            JDH_FUNCTION(int, add2, int a, int b) { return a + b; }   코드에서  var int call n = 별칭.add2(1, 2);
 *            돌려주는 형식은 값과 같음 (int · float · string · bit · compound) · 문장으로 불러도 됨 (값은 버림)
 *   선택:    JDH_INIT() { }   JDH_FRAME(dt) { }   JDH_STOP() { }
 *
 *   선언(jdl.json)의 형식 → C 의 형식
 *     int · bit → int      float → double      string · color → const char * (UTF-8 · 그 명령이 끝날 때까지만 유효)
 *     mat12 → double 두 개 (x, y)
 *     리스트 (항목 형식은 int · float · string · bit)
 *       "[int, string]"  (항목 수가 정해짐 · 8개까지) → 항목마다 하나씩:  int a, const char *b
 *       "[int, ...]"     (몇 개든 · 0개도)          → 배열과 개수:  const int *items, int n
 *                        float → const double *  · string → const char *const *  · bit → const int * (0 · 1)
 *     행렬 (숫자 · 행 순서: m[(행-1) * 열 수 + (열-1)])
 *       "matrix[2, 3]"   → const double *m
 *       크기 자리에 ... 를 쓰면 그 크기가 뒤에 붙음:  "matrix[..., 3]" → const double *m, int rows
 *                        "matrix[2, ...]" → const double *m, int cols    "matrix[..., ...]" → const double *m, int
 *                          rows, int cols
 *     예)  "params": ["[float, ...]"]   →   JDH_COMMAND(avg, const double *items, int n) { … }
 *     배열 · 글자는 그 명령이 끝날 때까지만 유효합니다 (바꾸지 말고 읽기만 · 남겨 두려면 복사).
 *     정해진 항목 수와 다르거나 항목 형식이 틀리면 엔진이 그 줄에서 오류를 냅니다 (int 는 소수점 아래를 버림).
 *   값의 형식:  int · bit → int      float → double      string → const char *
 *               compound → const char * (JSON 글자 — 엔진 1.6 부터):  "[1, \"a\", [2, 3]]" → compound
 *                 jaw.loadJson 과 같은 규칙: [ ] · 숫자 · 문자열 · true/false (1/0) · null (0) · 맨 바깥이 배열이
 *                   아니면 [값] · 빈 글자 = []
 *                 { } (객체) 나 올바르지 않은 JSON 은 그 값을 읽는 줄에서 오류
 */
#ifndef JDH_H
#define JDH_H
/* C · C++ 하위 언어 (엔진 1.8 · 코드에서  Use c "lib/x.c" call al;  ·  Use cpp "lib/x.cpp" call al;):
 *   JB_EXPORT 를 붙인 함수를 Jawbreaker 가 바로 부름 (값을 돌려받음) — jdh 가 선언을 읽어 같이 컴파일
 *     JB_EXPORT int add(int a, int b) { return a + b; }        → var int call n = al.add(1, 2);
 *   형식: int · bool → int · bit   double → float   const char * → string (돌려줄 땐 함수가 끝난 뒤에도 남는 곳 ·
 *     엔진이 복사)   void (돌려주지 않음)
 *   C++ 는 extern "C" 로 내보냄 (JB_EXPORT 가 붙여 줌) · 예외는 C 경계를 넘지 않게 함수 안에서 잡을 것 */
#ifdef __cplusplus
#define JB_EXPORT extern "C"
#else
#define JB_EXPORT
#endif
#ifdef __cplusplus
extern "C" {
#endif

/* JDH_IN_ENGINE: jdh build html · apk 가 라이브러리를 게임 엔진 (wasm) 안에 같이 컴파일할 때 — wasm 이라도 EXE 와
 * 같은 꼴 (이름 앞에 JDH_LIB · 엔진 함수를 바로 부름) */
#if defined(__wasm__) && !defined(JDH_IN_ENGINE)
#define JDH__EXPORT(n) __attribute__((export_name(#n)))
#define JDH__IMPORT(n) __attribute__((import_module("jdh"), import_name(#n)))
#else
#define JDH__EXPORT(n)
#define JDH__IMPORT(n)
#endif

/* 엔진이 주는 것 */
/* 디버그 로그에 한 줄 (print 와 같은 곳 · 내보낸 EXE 에서는 화면에 안 보임) */
JDH__IMPORT(log) void jdh_log(const char *text);
JDH__IMPORT(error) void jdh_error(const char *text); /* 오류로 실행을 멈춤 */
/* JB 함수 부르기 (엔진 1.8 · Kotlin 이 Java 를 부르듯) — fn = "라이브러리id.함수" (.jbl 의 func) · args = 인자 JSON
 *   배열 ("[1, \"a\", [2, 3]]")
 *   돌려준 값을 JSON 글자로 out 에 (n 바이트까지 · 끝 0) · 돌려주는 것은 전체 길이 (그 함수가 없으면 -1)
 *   JB 가 부른 명령 · 값 · 함수 안에서만 (같은 스레드) · 그 JB 함수 안에서는 기다리는 명령 (wait · sendto …) 을 못 씀
 *     (값 함수와 같음)
 *     double v = jdh_call_num("util.score", "[3, 4]");    char s[64]; jdh_call("util.name", "[]", s, sizeof s);  → s
 *       = "\"lee\"" (JSON) */
JDH__IMPORT(call) int jdh_call(const char *fn, const char *args_json, char *out, int n);
/* 보이는 글의 언어 — 라이브러리 폴더의 lang/<언어>.json (ko · en · ja · zh-CN · zh-TW · {"키": "글", …}) 을 jdh lib
 *   build 가 .jbx 에 넣음
 *   jdh_lang: 지금 언어 코드를 out 에 ("ko" · "en" · "ja" · "zh-CN" · "zh-TW" — Dev. 의 언어 · EXE 는 Windows 언어 ·
 *     웹은 브라우저 언어) · 돌려주는 것은 길이
 *   jdh_tr: 키의 글을 out 에 (지금 언어 → en → ko → 키 그대로) · 돌려주는 것은 전체 길이 (n 을 넘으면 잘림 · 끝 0)
 *     jdh_log(jdh_t("LOADED"));    →  lang/ko.json {"LOADED": "불러왔습니다"} · lang/en.json {"LOADED": "Loaded"} */
JDH__IMPORT(lang) int jdh_lang(char *out, int n);
JDH__IMPORT(tr) int jdh_tr(const char *key, char *out, int n);

/* JawHelper — C 파일을 .jb 처럼 실행 (흐름) · 다른 파일 실행 · 변수 집 (JawHelper.h 를 include 해도 같음)
 *   JAW_MAIN { … }            jaw.setup("x.c") · jaw.sendto("x.c") · setUpJaw("x.c") · 시작 파일 (project.jbs main =
 *     x.c) 로 실행될 때 여기부터
 *   setUpJaw("파일");         그 파일 (.jb · .py · .c · .cpp · 프로젝트 맨 위 기준) 을 같이 실행 — jaw.setup 과 같음
 *   sendJaw("파일");          그 파일로 넘어감 — 이 흐름 (JAW_MAIN) 은 여기서 끝 (돌아오지 않음 · jaw.sendto 와 같음)
 *   jawWait(ms);              차례를 놓고 기다림 (jaw.wait 와 같음) — 오래 도는 반복문에 넣어야 게임이 멈추지 않음
 *   jawVarInt("hp") · jawVarFloat · jawVarBit · jawVarMatrix("pos", 행, 열)   JB 의 var house 변수 자리 (주소 · 복사 없음)
 *   jawHouse(바이트 수)       변수 집 (jb_buf) — 없으면 만듦 (C 가 시작 파일일 때) */
JDH__IMPORT(jaw_setup) void jdh_jaw_setup(const char *path);
JDH__IMPORT(jaw_send) void jdh_jaw_send(const char *path);
JDH__IMPORT(jaw_wait) void jdh_jaw_wait(double ms);
/* 전송 (0.10.2) — 모든 언어 같은 우편함 · JB 는 jaw.transmittToOther("id", 값, 형식) · jaw.isTmed · jaw.TmCn("id", 형식)
 *   transmittToOther("id", "내용"[, "형식"]);   형식 = "int" · "float" · "bit" · "string" (빼면) · "matrix[행, 열]" ·
 *     "list" · "compound" — string 이 아니면 내용은 JSON 글자 ("70" · "[1, 2, 3]")
 *   isTransmitted("id") = 아직 읽지 않은 것이 있음 (1 · 0) · transmittType("id") = 온 형식 ("" = 온 적 없음)
 *   transmittContent("id"[, "형식"]) = 가장 최근 내용 (글자 · 형식을 적으면 다를 때 게임 오류 · 읽으면 isTransmitted
 *     는 0 · 같은 id 를 다시 읽을 때까지 그대로) */
JDH__IMPORT(jaw_transmit) void jdh_jaw_transmit(const char *id, const char *msg, const char *ty);
JDH__IMPORT(jaw_tmed) int jdh_jaw_tmed(const char *id);
JDH__IMPORT(jaw_tmty) const char *jdh_jaw_tmty(const char *id);
JDH__IMPORT(jaw_tmcn) const char *jdh_jaw_tmcn(const char *id, const char *want);
JDH__IMPORT(jaw_var) void *jdh_jaw_var(const char *name, int kind, int rows, int cols);
JDH__IMPORT(jaw_house) void *jdh_jaw_house(int bytes, int *n);
/* 엔진 명령을 바로 — jawCall("DisPlayer.setObjPos", "[\"hero\", [1, 2]]") · 별칭은 jawUse("DisPlayer", "dis") 뒤
 *   "dis.setObjPos"
 *   값을 돌려주는 명령: jawGet("DisPlayer.getObjX", "[\"hero\"]", out, n) → out = 그 값의 JSON · 형식이 틀리면 게임
 *     오류 (JB 와 같은 문구) */
JDH__IMPORT(jaw_cmd) int jdh_jaw_cmd(const char *cmd, const char *args_json, char *out, int n);
JDH__IMPORT(jaw_use) void jdh_jaw_use(const char *lib, const char *alias);
#define jawCall(cmd, args_json) ((void)jdh_jaw_cmd((cmd), (args_json), 0, 0))
#define jawGet(cmd, args_json, out, n) jdh_jaw_cmd((cmd), (args_json), (out), (n))
#define jawUse(lib, alias) jdh_jaw_use((lib), (alias))
#define setUpJaw(path) jdh_jaw_setup(path)
#define sendJaw(path) jdh_jaw_send(path)
#define jawWait(ms) jdh_jaw_wait(ms)
#define JDH__TM3(id, msg, ty, ...) jdh_jaw_transmit((id), (msg), (ty))
#define JDH__TC2(id, ty, ...) jdh_jaw_tmcn((id), (ty))
#define transmittToOther(...) JDH__TM3(__VA_ARGS__, "string", 0)
#define isTransmitted(id) jdh_jaw_tmed(id)
#define transmittType(id) jdh_jaw_tmty(id)
#define transmittContent(...) JDH__TC2(__VA_ARGS__, "", 0)
#define jawVarInt(name) ((int *)jdh_jaw_var((name), 1, 0, 0))
#define jawVarFloat(name) ((double *)jdh_jaw_var((name), 2, 0, 0))
#define jawVarBit(name) ((unsigned char *)jdh_jaw_var((name), 3, 0, 0))
#define jawVarMatrix(name, rows, cols) ((double *)jdh_jaw_var((name), 4, (rows), (cols)))

/* ---- 아래는 선언(jdl.json)의 "permissions" 에 적은 것만 쓸 수 있습니다 (안 적고 쓰면 jdh lib check 가 오류) ----
 *   좌표 · 크기는 오브젝트와 같은 화면 단위: (0, 0) = 화면 가운데 · 위쪽이 + · 카메라를 따름
 *   색은 "#rgb" · "#rrggbb" (오브젝트의 Color 와 같은 꼴)
 *   웹(Dev. · HTML · APK)에서는 엔진과 메시지로 주고받으므로 한 박자 늦을 수 있습니다:
 *     읽기 = 가장 최근에 받은 상태 · 쓰기 · 그리기 = 이 명령(또는 프레임)이 끝난 뒤 반영.  EXE 에서는 바로 반영됩니다.
 */

/* "draw" — 라이브러리마다 그리기 층 하나. 지울 때까지 남아 있음 (매 프레임 다시 그리려면 JDH_FRAME 에서 clear 후 그림)
 *   그린 것이 놓이는 곳은 jdh_draw_layer 로 고릅니다 (그 뒤에 그리는 것부터 · 고르지 않으면 JDH_LAYER_OWN · 엔진 1.4 부터):
 *     JDH_LAYER_OWN      오브젝트 위 · UI 아래 (n 은 쓰지 않음)
 *     JDH_LAYER_OBJECT   오브젝트 사이: n = dis.setObjLayer 와 같은 레이어 번호 — 번호가 n 이하인 오브젝트 위 · n
 *       보다 큰 오브젝트 아래
 *     JDH_LAYER_UI       화면에 고정 (카메라를 따르지 않음 · 배율 1) · UI 오브젝트 위 (n 은 쓰지 않음)
 *   한 층 안에서는 그린 순서대로 (나중 것이 위). jdh_draw_clear 는 어느 곳에 놓였든 이 라이브러리가 그린 것을 모두
 *     지웁니다 (고른 곳은 그대로). */
#define JDH_LAYER_OWN 0
#define JDH_LAYER_OBJECT 1
#define JDH_LAYER_UI 2
JDH__IMPORT(draw_layer) void jdh_draw_layer(int layer, int n);
JDH__IMPORT(draw_clear) void jdh_draw_clear(void);
/* 가운데 (x, y) · 너비 · 높이 */
JDH__IMPORT(draw_rect) void jdh_draw_rect(double x, double y, double w, double h, const char *color);
/* 가운데 (x, y) · 타원 */
JDH__IMPORT(draw_circle) void jdh_draw_circle(double x, double y, double w, double h, const char *color);
JDH__IMPORT(draw_line) void jdh_draw_line(double x1, double y1, double x2, double y2, double width, const char *color);
/* 가운데 (x, y) · size = 글자 높이 (dis.setText 와 같음) */
JDH__IMPORT(draw_text) void jdh_draw_text(double x, double y, double size, const char *text, const char *color);

/* "objects.read" — 있으면 1 (값을 out 에), 없으면 0 · 글자는 snprintf 처럼 (돌려주는 값 = 전체 길이, 없으면 -1) */
JDH__IMPORT(obj_exists) int jdh_obj_exists(const char *id);
JDH__IMPORT(obj_pos) int jdh_obj_pos(const char *id, double *x, double *y);
JDH__IMPORT(obj_scale) int jdh_obj_scale(const char *id, double *w, double *h);
JDH__IMPORT(obj_vel) int jdh_obj_vel(const char *id, double *vx, double *vy);
JDH__IMPORT(obj_color) int jdh_obj_color(const char *id, char *out, int n);
JDH__IMPORT(obj_text) int jdh_obj_text(const char *id, char *out, int n); /* 글자 오브젝트만 */

/* "objects.write" — 없는 오브젝트면 오류로 실행을 멈춤 */
JDH__IMPORT(obj_set_pos) void jdh_obj_set_pos(const char *id, double x, double y);
JDH__IMPORT(obj_set_scale) void jdh_obj_set_scale(const char *id, double w, double h);
JDH__IMPORT(obj_set_vel) void jdh_obj_set_vel(const char *id, double vx, double vy);
JDH__IMPORT(obj_set_color) void jdh_obj_set_color(const char *id, const char *color);
JDH__IMPORT(obj_set_text) void jdh_obj_set_text(const char *id, const char *text); /* 글자 오브젝트만 */

/* "files.read" — 이 프로젝트의 파일을 읽기만 (경로는 프로젝트 기준 · 사용자 라이브러리 .jbx 는 못 읽음)
 *   웹에서는 사용자가 허락한 경우에만 열립니다 (허락하지 않았으면 없는 파일처럼 -1) */
JDH__IMPORT(file_size) int jdh_file_size(const char *path); /* 바이트 수 · 없으면 -1 */
/* 앞에서부터 n 바이트까지 · 읽은 바이트 수 · 없으면 -1 */
JDH__IMPORT(file_read) int jdh_file_read(const char *path, void *buf, int n);

/* "files.write" — 이 프로젝트 안의 파일을 만들거나 덮어씀 (엔진 1.9.3 부터 · 경로는 프로젝트 기준 · 폴더는 알아서 만듦)
 *   코드 (.jb · .jbl) · project.jbs · 라이브러리 (.jbx) · 프로젝트 밖 (.. · 절대 경로) 은 안 됨 → -1
 *   웹에서는 사용자가 파일 허락을 한 경우에만 됩니다 (허락하지 않았으면 -1) · EXE 는 실행 폴더 (<이름>_data) 에 씀 */
JDH__IMPORT(file_write) int jdh_file_write(const char *path, const void *buf, int n); /* 쓴 바이트 수 · 못 쓰면 -1 */

/* "store" — Use Store call db; 와 같은 저장 모음 (엔진 1.9.3 부터 · 값은 JSON 글자 · 모음 이름은 글자 · 숫자 · _ · -
 *   64자까지)
 *   EXE: 실행 폴더의 data/<모음>.json · 웹 · HTML · APK: 그 기기의 브라우저 저장 공간 */
/* 1 = 넣음 · 0 = 이름이나 JSON 이 잘못됨 */
JDH__IMPORT(store_set) int jdh_store_set(const char *col, const char *key, const char *json);
/* JSON 글자 바이트 수 (out 이 작으면 잘림) · 없으면 -1 */
JDH__IMPORT(store_get) int jdh_store_get(const char *col, const char *key, char *out, int n);
JDH__IMPORT(store_remove) int jdh_store_remove(const char *col, const char *key); /* 1 = 지움 · 0 = 없었음 */
JDH__IMPORT(store_append) int jdh_store_append(const char *col, const char *json); /* 쌓인 수 · 0 = 잘못됨 */

/* "network" — HTTP 요청과 WebSocket (엔진 1.5 부터)
 *   모두 기다리지 않습니다: 걸어 두고, 다음 명령이나 JDH_FRAME 에서 상태를 물어봅니다 (같은 명령 안에서는 아직 진행 중).
 *   웹 (Dev. · HTML · APK) 에서는 사용자가 허락한 경우에만 됩니다 (허락하지 않았으면 0 을 돌려줌 = 실패).
 *   웹에서 HTTP 는 브라우저 규칙을 따릅니다: 서버가 다른 곳에서의 요청을 허용 (CORS · Access-Control-Allow-Origin)
 *     해야 응답을 읽을 수 있고,
 *     https 로 연 페이지에서는 http · ws 주소에 접속할 수 없습니다.  EXE 에는 이 제한이 없습니다.
 *   한도: 동시에 64개 · 응답 본문과 WebSocket 에 쌓인 메시지는 16MB 까지.  다 쓴 것은 close 로 돌려줍니다. */
/* HTTP: 요청을 시작하고 번호를 받음 (0 = 시작하지 못함). headers 는 "이름: 값\n이름: 값" (없으면 NULL) · body 는 n
 * 바이트 (없으면 NULL, 0) */
JDH__IMPORT(http_request)
int jdh_http_request(const char *method, const char *url, const char *headers, const void *body, int n);
/* -1 = 진행 중 · 0 = 실패 (연결하지 못함 · 막힘) · 그 밖 = HTTP 상태 (200 · 404 …) */
JDH__IMPORT(http_status) int jdh_http_status(int id);
JDH__IMPORT(http_size) int jdh_http_size(int id); /* 응답 본문의 바이트 수 (끝나기 전에는 0) */
/* 본문의 offset 부터 n 바이트까지 복사 · 복사한 바이트 수 */
JDH__IMPORT(http_read) int jdh_http_read(int id, int offset, void *buf, int n);
JDH__IMPORT(http_close) void jdh_http_close(int id); /* 이 요청을 잊음 (진행 중이면 결과를 버림) */
/* WebSocket: 연결을 시작하고 번호를 받음 (0 = 시작하지 못함) */
JDH__IMPORT(ws_open) int jdh_ws_open(const char *url); /* "ws://…" · "wss://…" */
JDH__IMPORT(ws_state) int jdh_ws_state(int id); /* 0 = 연결 중 · 1 = 열림 · 2 = 닫힘 · -1 = 실패 */
/* text = 1: 글자 (UTF-8) · 0: 바이트 — 보냈으면 1 */
JDH__IMPORT(ws_send) int jdh_ws_send(int id, const void *data, int n, int text);
JDH__IMPORT(ws_peek) int jdh_ws_peek(int id); /* 다음 메시지의 바이트 수 · 없으면 -1 */
/* 다음 메시지를 꺼냄 (n 바이트까지 복사 · 넘는 부분은 버림) — 메시지의 바이트 수 · 없으면 -1 */
JDH__IMPORT(ws_recv) int jdh_ws_recv(int id, void *buf, int n);
/* 닫고 잊음 (닫힌 뒤에도 남은 메시지는 close 전까지 읽을 수 있음) */
JDH__IMPORT(ws_close) void jdh_ws_close(int id);

/* "server" — 이 PC 의 포트를 열고 접속을 받는 서버 (엔진 1.6 부터 · EXE 에서만)
 *   웹 (Dev. · HTML · APK) 은 브라우저 안이라 포트를 열 수 없습니다: jdh_srv_listen 이 늘 0 (실패).
 *   한 포트에서 HTTP 요청과 WebSocket 접속을 같이 받습니다 (Upgrade: websocket 이면 WebSocket).
 *   https · wss 로 받으려면 jdh_srv_listen_tls (인증서 .pfx 가 필요 · 그 밖은 같음).
 *   모두 기다리지 않습니다: 받은 것은 쌓아 두고, 명령이나 JDH_FRAME 에서 jdh_srv_next · jdh_srv_ws 로 꺼냅니다.
 *   HTTP: 요청 하나 = 번호 하나. jdh_req_respond 로 답하면 그 번호는 끝 (30초 안에 답하지 않으면 엔진이 503 으로 답함
 *     · 연결은 요청마다 닫힘).
 *   WebSocket: jdh_srv_ws 가 준 번호는 jdh_ws_state · send · peek · recv · close 로 씁니다 (클라이언트로 연 것과 같음).
 *   한도: 서버 8개 · 받은 접속 (요청 + WebSocket) 동시에 192개 (WebSocket 은 그중 128개까지) · 요청 머리 64KB · 본문
 *     16MB (Content-Length 가 있는 것만 · chunked 는 411).
 *   보호: 머리 + 본문은 30초 안에 다 와야 함 (아니면 408) · 받는 중인 접속은 224개까지 (넘으면 바로 끊음) · 받는 중 ·
 *     답을 기다리는 본문은 모두 합쳐 256MB 까지 (넘으면 503)
 *   · 요청 줄 · 머리를 엄격히 읽음 (CRLF 만 · 이름에 빈칸 없음 · Content-Length 는 숫자만 — 틀리면 400 · 긴 경로 414)
 *     · jdh_req_respond 의 머리 중 제어 문자 (CR 등) 가 든 줄은 버림
 *   · 서버 WebSocket 은 jdh_ws_send 가 큐에 넣기만 하고 (16MB 를 넘으면 0) 따로 보냄 — 받지 않는 클라이언트가 게임을
 *     멈추지 못함 · 60초 조용하면 ping, 다시 60초면 닫음
 *   · 가리지 않은 틀 · 없는 opcode · 125 바이트를 넘는 제어 틀은 연결을 닫음. */
#define JDH_SRV_LOCAL 1 /* flags: 이 PC 안 (127.0.0.1) 에서 오는 접속만 받음 · 0 = 모든 주소 (방화벽이 물을 수 있음) */
/* 포트를 열고 서버 번호 (0 = 실패: 포트를 쓰는 중 · 막힘 · 웹) · port 0 = 비어 있는 아무 포트 */
JDH__IMPORT(srv_listen) int jdh_srv_listen(int port, int flags);
/* https · wss 로 받는 서버 (Windows 의 SChannel): pfx = 인증서와 개인 키가 든 .pfx 파일 · password = 그 비밀번호 (없으면 "")
 *   pfx 경로는 먼저 프로젝트 파일 (EXE 에 들어감 — 개인 키가 실행 파일 안에 들어가므로 배포할 때 주의) · 없으면
 *     디스크 (절대 경로 · 지금 폴더 · 실행 파일 폴더 기준)
 *   0 = 실패 (파일 없음 · 비밀번호 틀림 · 개인 키 없음 · 포트를 쓰는 중 · 웹).  받은 요청 · WebSocket 은
 *     jdh_srv_listen 과 같은 함수로 씁니다.
 *   개인 키는 여는 동안 이 사용자의 Windows 키 저장소에 두었다가 서버를 닫을 때 지웁니다 (강제로 끄면 남을 수 있음). */
JDH__IMPORT(srv_listen_tls) int jdh_srv_listen_tls(int port, int flags, const char *pfx, const char *password);
/* 디도스 막기 (엔진 1.7): max_bytes = 이 서버의 HTTP 본문 · WebSocket 메시지 최대 바이트 (0 = 기본 16MB · 16MB 까지)
 *   per_sec = 보낸 곳 (IP) 마다 초당 새 접속 수 · WebSocket 연결마다 초당 틀 수 (0 = 제한 없음)
 *   넘으면: 본문이 크면 413 · 메시지가 크면 WebSocket 을 1009 로 닫음 · 접속이 잦으면 바로 끊음 · 틀이 잦으면 1008 로
 *     닫음.  1 = 설정함 · 0 = 없는 서버 · 틀린 값 */
JDH__IMPORT(srv_limit) int jdh_srv_limit(int sid, int max_bytes, int per_sec);
JDH__IMPORT(srv_port) int jdh_srv_port(int sid); /* 실제로 연 포트 (port 0 으로 연 경우) · 없으면 0 */
JDH__IMPORT(srv_close) void jdh_srv_close(int sid); /* 더는 받지 않음 (이미 받은 요청 · WebSocket 은 그대로 씀) */
JDH__IMPORT(srv_next) int jdh_srv_next(int sid); /* 다음 HTTP 요청 번호 · 없으면 0 */
/* 새로 들어온 WebSocket 번호 · 없으면 0 (꺼내기 전에 온 메시지도 쌓여 있음) */
JDH__IMPORT(srv_ws) int jdh_srv_ws(int sid);
#define JDH_REQ_METHOD 0 /* "GET" · "POST" … */
#define JDH_REQ_PATH 1 /* "/a/b?x=1" (주소의 경로 · 물음표 뒤까지) */
#define JDH_REQ_HEADERS 2 /* "이름: 값\n이름: 값" */
#define JDH_REQ_ADDR 3 /* 보낸 쪽 "1.2.3.4:5678" */
/* 요청 (또는 서버가 받은 WebSocket) 의 정보를 글자로 — snprintf 처럼 (돌려주는 값 = 전체 길이 · 없는 번호면 -1) */
JDH__IMPORT(req_info) int jdh_req_info(int id, int what, char *out, int n);
JDH__IMPORT(req_size) int jdh_req_size(int rid); /* 요청 본문의 바이트 수 */
/* 본문의 offset 부터 n 바이트까지 · 복사한 바이트 수 */
JDH__IMPORT(req_read) int jdh_req_read(int rid, int offset, void *buf, int n);
/* 답함: status (200 · 404 …) · headers 는 "이름: 값\n…" (없으면 NULL · Content-Type 이 없으면 text/plain;
 * charset=utf-8) · body n 바이트 — 1 = 보냄 */
JDH__IMPORT(req_respond) int jdh_req_respond(int rid, int status, const char *headers, const void *body, int n);

#if defined(__wasm__) && !defined(JDH_IN_ENGINE)
#define JDH_COMMAND(name, ...) JDH__EXPORT(jdh_cmd_##name) void jdh_cmd_##name(__VA_ARGS__)
#define JDH_VALUE(type, name) JDH__EXPORT(jdh_val_##name) type jdh_val_##name(void)
#define JDH_FUNCTION(type, name, ...) JDH__EXPORT(jdh_cmd_##name) type jdh_cmd_##name(__VA_ARGS__)
#define JDH_INIT() JDH__EXPORT(jdh_init) void jdh_init(void)
#define JDH_FRAME(dt) JDH__EXPORT(jdh_frame) void jdh_frame(double dt)
#define JDH_STOP() JDH__EXPORT(jdh_stop) void jdh_stop(void)
#define JAW_MAIN JDH__EXPORT(jdh_main) void jdh_main(void)
#else
/* EXE: 여러 라이브러리가 한 실행 파일에 들어가므로 이름 앞에 라이브러리 표시(JDH_LIB · jdh build exe 가 정함)를 붙임 */
#ifndef JDH_LIB
#define JDH_LIB lib
#endif
#define JDH__N3(l, k, n) jdh_##l##_##k##_##n
#define JDH__N2(l, k, n) JDH__N3(l, k, n)
#define JDH__H3(l, n) jdh_##l##_##n
#define JDH__H2(l, n) JDH__H3(l, n)
#define JDH_COMMAND(name, ...) void JDH__N2(JDH_LIB, cmd, name)(__VA_ARGS__)
#define JDH_VALUE(type, name) type JDH__N2(JDH_LIB, val, name)(void)
#define JDH_FUNCTION(type, name, ...) type JDH__N2(JDH_LIB, cmd, name)(__VA_ARGS__)
#define JDH_INIT() void JDH__H2(JDH_LIB, init)(void)
#define JDH_FRAME(dt) void JDH__H2(JDH_LIB, frame)(double dt)
#define JDH_STOP() void JDH__H2(JDH_LIB, stop)(void)
#define JAW_MAIN void JDH__H2(JDH_LIB, main)(void)
#endif

#include <stdlib.h>

/* jdh_call 의 숫자 결과 (int · float · bit) — 없는 함수거나 숫자가 아니면 0 */
/* jdh_tr 의 결과를 바로 글자로 (1KB 까지 · 칸 8개를 돌려 씀 — 남겨 두려면 복사) */
static inline const char *jdh_t(const char *key) {
    static char b[8][1024];
    static int k;
    char *o = b[k++ & 7];
    jdh_tr(key, o, (int)sizeof b[0]);
    return o;
}

static inline double jdh_call_num(const char *fn, const char *args_json) {
    char b[64];
    if (jdh_call(fn, args_json, b, (int)sizeof b) < 0) return 0;
    return strtod(b, NULL);
}

/* C · C++ 하위 언어에서 리스트 · 행렬 · compound 를 주고받는 형식 (JB_EXPORT 함수의 인자 · 돌려주는 값)
 *   jb_ints v, int n      ← [int, ...]  (리스트 · compound 의 숫자)      jb_floats v, int n  ← [float, ...]
 *   jb_strs v, int n      ← [string, ...]                                jb_matrix m, int rows, int cols  ← 아무 크기
 *     행렬 (행 순서)
 *   jb_json j             ← compound · list 를 JSON 글자로 · 돌려줄 때도 jb_json (→ compound) */
typedef const int *jb_ints;
typedef const double *jb_floats;
typedef const char *const *jb_strs;
typedef const double *jb_matrix;
typedef const char *jb_json;

/* 공유 버퍼: JB 의 jaw.share(바이트 수) 로 만든 data — 복사 없이 같은 메모리 (p = 시작 · n = 바이트 수)
 *   p 는 프로그램이 끝날 때까지 같은 자리라 저장해 두고 다음 호출에서 써도 됨 · 크기는 안 바뀜 */
typedef struct {
    void *p;
    int n;
} jb_buf;

static inline jb_buf jawHouse(int bytes) {
    jb_buf b;
    b.p = jdh_jaw_house(bytes, &b.n);
    return b;
}
#if defined(__wasm__) && !defined(JDH_IN_ENGINE)
#include <stdlib.h>

/* 엔진이 문자열 · 리스트 · 행렬 인자를 넣어 두는 자리 (명령마다 비움 · 8바이트 맞춤) — 건드리지 않아도 됩니다
 *   64KB 를 넘는 것은 malloc 으로 따로 잡았다가 다음 명령 때 돌려줌 */
JDH__EXPORT(jdh_scratch) __attribute__((weak)) char *jdh_scratch(int n) {
    static char buf[65536] __attribute__((aligned(8)));
    static int used;
    static void **big;
    static int nbig, capbig;
    if (n < 0) {
        used = 0;
        for (int i = 0; i < nbig; i++) free(big[i]);
        nbig = 0;
        return buf;
    }
    n = (n + 7) & ~7;
    if (n <= (int)sizeof buf - used) {
        char *p = buf + used;
        used += n;
        return p;
    }
    if (nbig == capbig) {
        void **nb = (void **)realloc(big, sizeof(void *) * (capbig ? capbig * 2 : 8));
        if (!nb) return 0;
        big = nb;
        capbig = capbig ? capbig * 2 : 8;
    }
    char *p = (char *)malloc((size_t)n);
    if (!p) return 0;
    big[nbig++] = p;
    return p;
}
#endif

#ifdef __cplusplus
}
#endif
#endif
