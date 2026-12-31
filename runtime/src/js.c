/* JS 하위 언어 — QuickJS (runtime/vendor/quickjs) 를 실행기 안에서
 *   Use js "lib/x.js" call al;   → al.함수(…) 로 그 파일의 함수 (맨 위 function · export function) 를 부름 (값은 JSON
 *     · 파이썬과 같은 꼬리표)
 *   jaw.setup("x.js") · sendto · setUpJaw · sendJaw · 시작 파일 = 흐름 (파일 맨 위부터 · 흐름마다 제 JS 런타임)
 *   JawHelper: import { setUpJaw, sendJaw, jawWait, jawVar, jawHouse, jaw, transmittToOther, isTransmitted,
 *     transmittContent, transmittType } from "JawHelper";  (· require("JawHelper") · 전역 JawHelper)
 *   공유 버퍼 (jaw.share) = ArrayBuffer (복사 없음) · 변수 집 = 형식 배열 (Int32Array · Float64Array · Uint8Array)
 *   QuickJS 는 jdh 가 JS 를 쓰는 게임에만 넣음 (-DJB_JS) — 없으면 아래 stub 이 알림 */
#include "jb.h"
#include "rt.h"
#include "jdh_native.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>

#ifndef JB_JS
const JdhLib *js_lib_find(const char *id) {
    if (strcmp(id, "js") && strncmp(id, "js:", 3)) return NULL;
    jb_fail(
        "", 0,
        "Use js%s%s%s: JS 하위 언어는 jdh run (· jdh build) 으로 실행합니다 — 실행기에 JS 엔진 (QuickJS) 을 같이 컴파일해 넣습니다",
        id[2] ? " \"" : "", id[2] ? id + 3 : "", id[2] ? "\"" : "");
    return NULL;
}

const char *js_flow(const char *path) {
    jb_fail(
        path, 0,
        "JS 파일 (%s) 은 jdh run (· jdh build) 으로 실행합니다 — 실행기에 JS 엔진 (QuickJS) 을 같이 컴파일해 넣습니다",
        path);
    return NULL;
}

void js_start(void) {}
#else
#include "quickjs/quickjs.h"

extern void jdh_jaw_use(const char *id, const char *alias);
extern char *jdh__jawcall_safe(const char *cmd, const char *args);
extern int house_find(const char *name, int *ty, int *r, int *c, void **p);
extern const char *jdh__cur(void);
extern const JdhCmd *jdh__cmd(void);
extern int jdh__nargs(void);
extern void jdh__raw_fail(const char *text);

static const char *PRELUDE =
    "(function(){\n"
    "const N = globalThis.__jbn; delete globalThis.__jbn;\n"
    "const str = x => { if (typeof x === 'string') return x; try { const j = JSON.stringify(x); "
    "return j === undefined ? String(x) : j; } catch (e) { return String(x); } };\n"
    "const pr = (...a) => N.print(a.map(str).join(' '));\n"
    "globalThis.console = { log: pr, info: pr, warn: pr, error: pr, debug: pr };\n"
    "globalThis.print = pr;\n"
    "class JawSend { constructor(t) { this.__jawsend = t; } }\n"
    "const conv = v => { if (v instanceof ArrayBuffer) return Array.from(new Uint8Array(v)); "
    "if (ArrayBuffer.isView(v)) return Array.from(v);\n"
    "  if (Array.isArray(v)) return v.map(conv); "
    "if (v && typeof v === 'object') return Object.entries(v).map(([k, x]) => [k, conv(x)]); return v; "
    "};\n"
    "const hexb = h => { const u = new Uint8Array(h.length >> 1); for (let i = 0; i < u.length; "
    "i++) u[i] = parseInt(h.substr(i * 2, 2), 16); return u; };\n"
    "const dec = s => JSON.parse(s, (k, v) => (v && typeof v === 'object' && !Array.isArray(v)) "
    "? ('\\u0001m' in v ? N.mem(v['\\u0001m'][0], v['\\u0001m'][1]) : '\\u0001d' in v ? hexb(v['\\u0001d']) "
    ": v) : v);\n"
    "const enc = v => { if (v === undefined || v === null) return 'n'; if (typeof v === 'boolean') return v ? 'b1' : 'b0';\n"
    "  if (typeof v === 'number') return Number.isInteger(v) && Math.abs(v) < 9e15 ? 'i' + v : 'f' + v; "
    "if (typeof v === 'string') return 's' + v;\n"
    "  if (v instanceof ArrayBuffer || v instanceof Uint8Array) { "
    "const u = v instanceof ArrayBuffer ? new Uint8Array(v) : v; let h = ''; "
    "for (const b of u) h += (b < 16 ? '0' : '') + b.toString(16); return 'd' + h; }\n"
    "  return 'j' + JSON.stringify(conv(v)); };\n"
    "const mk = p => new Proxy(function () {}, {\n"
    "  get: (t, k) => { if (typeof k !== 'string') return undefined; "
    "if (!p && k === 'use') return (id, al) => N.use(String(id), String(al));\n"
    "    if (!p && k === 'call') return (c, ...a) => mk(String(c))(...a); return mk(p ? p + '.' + k : k); },\n"
    "  apply: (t, s, a) => { const r = N.cmd(p, JSON.stringify(a.map(conv))); "
    "if (r[0] === 'e') throw new Error(r.slice(1)); "
    "return r === 'n' ? undefined : JSON.parse(r.slice(1)); } });\n"
    "const H = {\n"
    "  setUpJaw: p => { N.setup(String(p)); },\n"
    "  sendJaw: p => { throw new JawSend(N.send(String(p))); },\n"
    "  jawWait: (ms = 0) => { N.wait(+ms || 0); },\n"
    "  jawVar: n => { const r = N.varbuf(String(n)), k = r[0], b = r[3];\n"
    "    return k === 1 ? new Int32Array(b, 0, 1) : k === 2 ? new Float64Array(b, 0, 1) "
    ": k === 3 ? new Uint8Array(b, 0, 1) : new Float64Array(b, 0, r[1] * r[2]); },\n"
    "  jawHouse: (n = 65536) => N.house(n | 0),\n"
    "  transmittToOther: (i, m, t = 'string') => { t = String(t); "
    "N.tmsend(String(i), t === 'string' ? String(m) : t === 'bit' ? (m ? '1' : '0') "
    ": t === 'int' ? String(Math.trunc(Number(m))) : t === 'float' ? String(Number(m)) "
    ": JSON.stringify(conv(m)), t); },\n"
    "  isTransmitted: i => N.tmed(String(i)),\n"
    "  transmittType: i => N.tmty(String(i)),\n"
    "  transmittContent: (i, t) => { const ty = N.tmty(String(i)), s = N.tmcn(String(i), t ? String(t) : '');\n"
    "    return !ty || ty === 'string' ? s : ty === 'int' || ty === 'float' ? Number(s) "
    ": ty === 'bit' ? Number(s) !== 0 : JSON.parse(s); },\n"
    "  jaw: mk('')\n"
    "};\n"
    "globalThis.JawHelper = H; globalThis.__jbenc = enc; globalThis.__jbdec = dec;\n"
    "globalThis.require = n => { if (n === 'JawHelper') return H; "
    "throw new Error('require(\"' + n + '\"): JawHelper 만 됩니다 (다른 파일은 import)'); };\n"
    "globalThis.__jbcall = (name, json) => { const m = globalThis.__jbmod; const f = (m && m[name]) || globalThis[name];\n"
    "  if (typeof f !== 'function') return 'e' + name + ' 은(는) "
    "부를 수 있는 함수가 아닙니다 (맨 위의 function · export function)'; return enc(f(...dec(json))); };\n"
    "})();\n";

/* ── 네이티브 (__jbn) ── */
static JSValue nPrint(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    const char *s = n ? JS_ToCString(c, a[0]) : NULL;
    gil_unlock();
    fputs(s ? s : "", stdout);
    fputc('\n', stdout);
    fflush(stdout);
    gil_lock();
    if (s) JS_FreeCString(c, s);
    return JS_UNDEFINED;
}

static JSValue nSetup(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    const char *s = n ? JS_ToCString(c, a[0]) : NULL;
    jdh_jaw_setup(s ? s : "");
    if (s) JS_FreeCString(c, s);
    return JS_UNDEFINED;
}

static const char *flowPathJs(const char *raw) { /* sendJaw 의 대상 (run.c 의 flowPath 와 같은 검사) */
    char *n = path_resolve(raw ? raw : "", "");
    if (!n || !proj_file(n)) {
        char sh[200];
        snprintf(sh, sizeof sh, "%.180s", raw ? raw : "");
        free(n);
        jb_fail("", 0, "sendJaw: 프로젝트에 '%s' 파일이 없습니다", sh);
    }
    const char *p = proj_file(n)->path;
    free(n);
    if (!rt_foreign_kind(p)) {
        size_t L = strlen(p);
        if (L < 3 || strcmp(p + L - 3, ".jb"))
            jb_fail("", 0, "sendJaw: .jb · .py · .js · .c · .cpp 파일만 실행할 수 있습니다 (%s)", p);
        if (!task_by_path(p))
            jb_fail(
                "", 0,
                "sendJaw(\"%s\"): 검사 때 찾지 못한 .jb 파일입니다 — 경로를 따옴표 안의 글자 상수로 적어야 실행 전에 검사됩니다",
                p);
    }
    return p;
}

static JSValue nSend(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    const char *s = n ? JS_ToCString(c, a[0]) : NULL;
    const char *p = flowPathJs(s);
    if (s) JS_FreeCString(c, s);
    return JS_NewString(c, p);
}

/* (0.10.2) 전송 */
static JSValue nTmSend(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    if (n < 3) return JS_UNDEFINED;
    const char *x = JS_ToCString(c, a[0]), *y = JS_ToCString(c, a[1]), *z = JS_ToCString(c, a[2]);
    if (x && y && z) jdh_jaw_transmit(x, y, z);
    if (x) JS_FreeCString(c, x);
    if (y) JS_FreeCString(c, y);
    if (z) JS_FreeCString(c, z);
    return JS_UNDEFINED;
}

static JSValue nTmty(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    const char *x = n ? JS_ToCString(c, a[0]) : NULL;
    JSValue r = JS_NewString(c, jdh_jaw_tmty(x));
    if (x) JS_FreeCString(c, x);
    return r;
}

static JSValue nTmed(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    const char *x = n ? JS_ToCString(c, a[0]) : NULL;
    int r = jdh_jaw_tmed(x);
    if (x) JS_FreeCString(c, x);
    return JS_NewBool(c, r);
}

static JSValue nTmcn(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    const char *x = n ? JS_ToCString(c, a[0]) : NULL, *w = n > 1 ? JS_ToCString(c, a[1]) : NULL;
    JSValue r = JS_NewString(c, jdh_jaw_tmcn(x, w));
    if (x) JS_FreeCString(c, x);
    if (w) JS_FreeCString(c, w);
    return r;
}

static JSValue nWait(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    double ms = 0;
    if (n) JS_ToFloat64(c, &ms, a[0]);
    jdh_jaw_wait(ms);
    return JS_UNDEFINED;
}

/* 지우는 함수 없음 = 엔진의 메모리 그대로 (복사 없음) */
static JSValue extBuf(JSContext *c, void *p, size_t len) {
    return JS_NewArrayBuffer(c, (uint8_t *)p, len, NULL, NULL, 0);
}

static JSValue nVarbuf(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    const char *s = n ? JS_ToCString(c, a[0]) : NULL;
    int ty, r, cc;
    void *p;
    jdh_jaw_var(s ? s : "", 0, 0, 0);
    house_find(s ? s : "", &ty, &r, &cc, &p);
    if (s) JS_FreeCString(c, s);
    int k = ty == TY_INT ? 1 : ty == TY_FLOAT ? 2 : ty == TY_BIT ? 3 : 4;
    size_t len = k == 1 ? 4 : k == 3 ? 1 : k == 2 ? 8 : (size_t)8 * r * cc;
    JSValue o = JS_NewArray(c);
    JS_SetPropertyUint32(c, o, 0, JS_NewInt32(c, k));
    JS_SetPropertyUint32(c, o, 1, JS_NewInt32(c, r));
    JS_SetPropertyUint32(c, o, 2, JS_NewInt32(c, cc));
    JS_SetPropertyUint32(c, o, 3, extBuf(c, p, len));
    return o;
}

static JSValue nHouse(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    int32_t b = 65536;
    if (n) JS_ToInt32(c, &b, a[0]);
    int sz = 0;
    void *p = jdh_jaw_house(b, &sz);
    return extBuf(c, p, (size_t)sz);
}

static JSValue nMem(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    double ad = 0, len = 0;
    if (n > 1) {
        JS_ToFloat64(c, &ad, a[0]);
        JS_ToFloat64(c, &len, a[1]);
    }
    return extBuf(c, (void *)(uintptr_t)ad, (size_t)len);
}

static JSValue nUse(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    if (n < 2) return JS_UNDEFINED;
    const char *x = JS_ToCString(c, a[0]), *y = JS_ToCString(c, a[1]);
    jdh_jaw_use(x, y);
    JS_FreeCString(c, x);
    JS_FreeCString(c, y);
    return JS_UNDEFINED;
}

static JSValue nCmd(JSContext *c, JSValueConst t, int n, JSValueConst *a) {
    (void)t;
    if (n < 2) return JS_NewString(c, "e인자가 모자랍니다");
    const char *x = JS_ToCString(c, a[0]), *y = JS_ToCString(c, a[1]);
    char *r = jdh__jawcall_safe(x ? x : "", y ? y : "[]");
    JS_FreeCString(c, x);
    JS_FreeCString(c, y);
    JSValue v = JS_NewString(c, r);
    free(r);
    return v;
}

/* ── 런타임 하나 (흐름마다 · Use js 파일마다) ── */
typedef struct {
    JSRuntime *rt;
    JSContext *cx;
} JsVM;

static char *jsLoadName(const char *name) { /* import "x.js" 의 이름 → 프로젝트 파일 */
    char *n = path_resolve(name, "");
    if (n && proj_file(n)) return n;
    free(n);
    char *w = jb_fmt("%s.js", name);
    n = path_resolve(w, "");
    free(w);
    if (n && proj_file(n)) return n;
    free(n);
    return NULL;
}

static JSModuleDef *jsLoader(JSContext *c, const char *name, void *op) {
    (void)op;
    const char *src;
    char *path = NULL;
    if (!strcmp(name, "JawHelper"))
        src = "const H = globalThis.JawHelper; export const setUpJaw = H.setUpJaw, sendJaw = H.sendJaw, "
              "jawWait = H.jawWait, jawVar = H.jawVar, jawHouse = H.jawHouse, jaw = H.jaw, "
              "transmittToOther = H.transmittToOther, isTransmitted = H.isTransmitted, "
              "transmittContent = H.transmittContent, transmittType = H.transmittType; export default H;";
    else {
        path = jsLoadName(name);
        src = path ? proj_text(path) : NULL;
    }
    if (!src) {
        JS_ThrowReferenceError(c, "import \"%s\": 프로젝트에 그 파일이 없습니다", name);
        free(path);
        return NULL;
    }
    JSValue fv = JS_Eval(c, src, strlen(src), path ? proj_file(path)->path : name,
                         JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
    free(path);
    if (JS_IsException(fv)) return NULL;
    JSModuleDef *m = JS_VALUE_GET_PTR(fv);
    JS_FreeValue(c, fv);
    return m;
}

#include <setjmp.h>
extern __thread jmp_buf *JB_CATCH;
extern __thread char JB_CATCH_MSG[1024];
extern void jdh__save(void);
extern void jdh__restore(void);
static JSCFunction *NATS[64];
static int NNAT;

/* (0.10.2) JawHelper 의 엔진 오류 → JS 예외 (Error · 잡지 않으면 그 줄과 함께 게임 오류) */
static JSValue natGuard(JSContext *c, JSValueConst t, int n, JSValueConst *a, int k) {
    jmp_buf jb;
    jmp_buf *prev = JB_CATCH;
    JB_CATCH = &jb;
    jdh__save();
    if (setjmp(jb)) {
        JB_CATCH = prev;
        jdh__restore();
        return JS_ThrowInternalError(c, "%s", JB_CATCH_MSG);
    }
    JSValue r = NATS[k](c, t, n, a);
    JB_CATCH = prev;
    return r;
}

static void fn(JSContext *c, JSValue o, const char *name, JSCFunction *f, int n) {
    int k = 0;
    while (k < NNAT && NATS[k] != f) k++;
    if (k == NNAT) {
        if (NNAT >= 64) {
            JS_SetPropertyStr(c, o, name, JS_NewCFunction(c, f, name, n));
            return;
        }
        NATS[NNAT++] = f;
    }
    JS_SetPropertyStr(c, o, name, JS_NewCFunctionMagic(c, natGuard, name, n, JS_CFUNC_generic_magic, k));
}

static JsVM *vmNew(void) {
    JsVM *v = jb_calloc(sizeof(JsVM));
    v->rt = JS_NewRuntime();
    JS_SetMaxStackSize(v->rt, 0); /* 흐름마다 스레드가 달라 스택 검사는 끔 (스레드 스택 32MB) */
    JS_SetModuleLoaderFunc(v->rt, NULL, jsLoader, NULL);
    v->cx = JS_NewContext(v->rt);
    JSValue g = JS_GetGlobalObject(v->cx), o = JS_NewObject(v->cx);
    fn(v->cx, o, "print", nPrint, 1);
    fn(v->cx, o, "setup", nSetup, 1);
    fn(v->cx, o, "send", nSend, 1);
    fn(v->cx, o, "wait", nWait, 1);
    fn(v->cx, o, "tmsend", nTmSend, 3);
    fn(v->cx, o, "tmed", nTmed, 1);
    fn(v->cx, o, "tmty", nTmty, 1);
    fn(v->cx, o, "tmcn", nTmcn, 2);
    fn(v->cx, o, "varbuf", nVarbuf, 1);
    fn(v->cx, o, "house", nHouse, 1);
    fn(v->cx, o, "mem", nMem, 2);
    fn(v->cx, o, "use", nUse, 2);
    fn(v->cx, o, "cmd", nCmd, 2);
    JS_SetPropertyStr(v->cx, g, "__jbn", o);
    JS_FreeValue(v->cx, g);
    JSValue r = JS_Eval(v->cx, PRELUDE, strlen(PRELUDE), "<JawHelper>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(r)) jb_fail("", 0, "JS: 도우미 코드를 돌리지 못했습니다");
    JS_FreeValue(v->cx, r);
    return v;
}

static void pump(JsVM *v) {
    JSContext *c2;
    while (JS_ExecutePendingJob(v->rt, &c2) > 0) {
    }
}

/* 오류 → "글 (파일:줄)" · sendJaw 면 *send 에 경로 */
static char *excText(JsVM *v, const char **send, const char *dfile, int *line, char *file, size_t fn_) {
    JSValue e = JS_GetException(v->cx);
    char *out = NULL;
    *line = 0;
    file[0] = 0;
    if (JS_IsObject(e)) {
        JSValue s = JS_GetPropertyStr(v->cx, e, "__jawsend");
        if (JS_IsString(s) && send) {
            const char *p = JS_ToCString(v->cx, s);
            *send = jb_in(p);
            JS_FreeCString(v->cx, p);
            JS_FreeValue(v->cx, s);
            JS_FreeValue(v->cx, e);
            return NULL;
        }
        JS_FreeValue(v->cx, s);
    }
    const char *m = JS_ToCString(v->cx, e);
    out = jb_strdup(m ? m : "?");
    if (m) JS_FreeCString(v->cx, m);
    if (JS_IsObject(e)) { /* stack: "    at f (파일:줄)" · "    at 파일:줄" — 프로젝트 파일인 첫 줄 */
        JSValue st = JS_GetPropertyStr(v->cx, e, "stack");
        const char *s = JS_IsString(st) ? JS_ToCString(v->cx, st) : NULL;
        for (const char *q = s; q && *q && !*file;) {
            const char *nl = strchr(q, '\n');
            size_t L = nl ? (size_t)(nl - q) : strlen(q);
            char ln_[512];
            snprintf(ln_, sizeof ln_, "%.*s", (int)(L < 511 ? L : 511), q);
            char *a = strstr(ln_, "at ");
            if (a) {
                a += 3;
                char *par = strchr(a, '(');
                if (par) a = par + 1;
                char *col = strrchr(a, ':');
                int k;
                if (col && sscanf(col + 1, "%d", &k) == 1) {
                    *col = 0;
                    if (proj_file(a)) {
                        snprintf(file, fn_, "%s", a);
                        *line = k;
                    }
                }
            }
            q = nl ? nl + 1 : NULL;
        }
        if (s) JS_FreeCString(v->cx, s);
        JS_FreeValue(v->cx, st);
    }
    if (!*file) snprintf(file, fn_, "%s", dfile);
    JS_FreeValue(v->cx, e);
    return out;
}

static int isModuleSrc(const char *s) { /* 줄 머리에 import · export */
    for (const char *q = s; q && *q;) {
        while (*q == ' ' || *q == '\t') q++;
        if ((!strncmp(q, "import", 6) && (q[6] == ' ' || q[6] == '{' || q[6] == '"' || q[6] == '\'')) ||
            (!strncmp(q, "export", 6) && (q[6] == ' ' || q[6] == '{')))
            return 1;
        q = strchr(q, '\n');
        if (q) q++;
    }
    return 0;
}

/* ── 흐름 (jaw.setup · sendto · setUpJaw · sendJaw · 시작 파일) ── */
const char *js_flow(const char *path) {
    const char *src = proj_text(path);
    if (!src) jb_fail(path, 0, "JS: 프로젝트에 '%s' 파일이 없습니다", path);
    JsVM *v = vmNew();
    JSValue r = JS_Eval(v->cx, src, strlen(src), path, isModuleSrc(src) ? JS_EVAL_TYPE_MODULE : JS_EVAL_TYPE_GLOBAL);
    const char *send = NULL;
    if (JS_IsException(r)) {
        int line;
        char file[512];
        char *m = excText(v, &send, path, &line, file, sizeof file);
        if (!send) jb_fail(file, line, "JS: %s", m);
        free(m);
    } else {
        JS_FreeValue(v->cx, r);
        pump(v);
    }
    return send; /* 런타임은 놓지 않음 (흐름에서 만든 형식 배열이 엔진 메모리를 가리킬 수 있어 · 흐름은 몇 개 안 됨) */
}

/* ── Use js "x.js" call al; ── */
typedef struct {
    char *path;
    JsVM *vm;
    JdhLib lib;
    JdhCmd cmds[256];
    int n;
} JsMod;

static JsMod **JMODS;
static int NJMODS;
static char *JLAST;
static void jsCall(const JdhArg *a, JdhArg *o);
static int isModuleSrc(const char *s);

static int exportedAt(const char *src, const char *q) { /* q (function) 앞이 export (· export async) 인지 */
    const char *p = q;
    while (p > src && (p[-1] == ' ' || p[-1] == '\t')) p--;
    if (p - src >= 5 && !strncmp(p - 5, "async", 5)) {
        p -= 5;
        while (p > src && (p[-1] == ' ' || p[-1] == '\t')) p--;
    }
    return p - src >= 6 && !strncmp(p - 6, "export", 6);
}

static void scanFns(JsMod *m, const char *src) { /* 맨 위 단계 function 이름(…) (모듈 파일이면 export function 만) */
    int depth = 0, mod = isModuleSrc(src);
    const char *q = src;
    while (*q && m->n < 256) {
        if (*q == '/' && q[1] == '/') {
            while (*q && *q != '\n') q++;
            continue;
        }
        if (*q == '/' && q[1] == '*') {
            const char *e = strstr(q + 2, "*/");
            q = e ? e + 2 : q + strlen(q);
            continue;
        }
        if (*q == '"' || *q == '\'' || *q == '`') {
            char c = *q++;
            while (*q && *q != c) {
                if (*q == '\\' && q[1]) q++;
                q++;
            }
            if (*q) q++;
            continue;
        }
        if (*q == '{') {
            depth++;
            q++;
            continue;
        }
        if (*q == '}') {
            depth--;
            q++;
            continue;
        }
        if (depth == 0 && !strncmp(q, "function", 8) &&
            (q == src || !(isalnum((unsigned char)q[-1]) || q[-1] == '_' || q[-1] == '$'))) {
            const char *p = q + 8;
            if (*p == '*') p++;
            while (*p == ' ' || *p == '\t') p++;
            const char *b = p;
            while (isalnum((unsigned char)*p) || *p == '_' || *p == '$') p++;
            const char *ne = p;
            if (p > b && *b != '_' && (!mod || exportedAt(src, q))) {
                while (*p == ' ' || *p == '\t') p++;
                int np = 0, varg = 0, any = 0;
                if (*p == '(') {
                    int d = 0;
                    for (p++; *p && !(*p == ')' && d == 0); p++) {
                        if (*p == '(' || *p == '[' || *p == '{') d++;
                        else if (*p == ')' || *p == ']' || *p == '}') d--;
                        else if (*p == ',' && !d) {
                            np++;
                            any = 0;
                            continue;
                        } else if (*p == '.' && p[1] == '.' && p[2] == '.') varg = 1;
                        if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') any = 1;
                    }
                    if (any) np++;
                }
                JdhCmd *c = &m->cmds[m->n++];
                memset(c, 0, sizeof *c);
                c->name = jb_intern(b, (size_t)(ne - b));
                c->np = np - varg;
                if (c->np > 8) c->np = 8;
                for (int i = 0; i < c->np; i++) c->p[i].t = JDH_T_ANY;
                c->npmin = 0;
                c->varg = varg;
                c->py = 1;
                c->rt = JDH_T_ANY;
                c->call = jsCall;
            }
            q = p;
            continue;
        }
        q++;
    }
}

/* ── Use js call j;  j.exec("코드");  j.eval("식") → 값  j.set("이름", 값);  j.get("이름") → 값 (파이썬의 py.exec ·
 * eval · set · get 과 같음 · 실행기 안의 JS 하나) ── */
static JdhLib INL;
static JdhCmd INLC[4];
static JsVM *IVM;

static void jsInline(const JdhArg *a, JdhArg *o) {
    const JdhCmd *cm = jdh__cmd();
    if (!IVM) IVM = vmNew();
    JSContext *c = IVM->cx;
    JSValue r;
    const char *code = a[0].s ? a[0].s : "";
    if (!strcmp(cm->name, "exec") || !strcmp(cm->name, "eval"))
        r = JS_Eval(c, code, strlen(code), !strcmp(cm->name, "exec") ? "<js.exec>" : "<js.eval>", JS_EVAL_TYPE_GLOBAL);
    else if (!strcmp(cm->name, "set")) {
        JSValue g = JS_GetGlobalObject(c), d = JS_GetPropertyStr(c, g, "__jbdec");
        char *w = jb_fmt("[%s]", a[1].s && *a[1].s ? a[1].s : "null");
        JSValue arg = JS_NewString(c, w);
        free(w);
        JSValue arr = JS_Call(c, d, JS_UNDEFINED, 1, &arg);
        JS_FreeValue(c, arg);
        JS_FreeValue(c, d);
        if (JS_IsException(arr)) r = arr;
        else {
            JS_SetPropertyStr(c, g, code, JS_GetPropertyUint32(c, arr, 0));
            JS_FreeValue(c, arr);
            r = JS_UNDEFINED;
        }
        JS_FreeValue(c, g);
    } else { /* get */
        JSValue g = JS_GetGlobalObject(c);
        JSAtom at = JS_NewAtom(c, code);
        int has = JS_HasProperty(c, g, at);
        JS_FreeAtom(c, at);
        if (has <= 0) {
            JS_FreeValue(c, g);
            jdh__raw_fail(jb_fmt("JS 변수 '%s' 이(가) 없습니다 (js.exec 나 js.set 으로 먼저 만듭니다)", code));
        }
        r = JS_GetPropertyStr(c, g, code);
        JS_FreeValue(c, g);
    }
    if (JS_IsException(r)) {
        int line;
        char file[512];
        char *t = excText(IVM, NULL, "<js>", &line, file, sizeof file);
        jdh__raw_fail(jb_fmt("JS: %s", t));
    }
    pump(IVM);
    if (!cm->rt) {
        JS_FreeValue(c, r);
        return;
    }
    JSValue g = JS_GetGlobalObject(c), e = JS_GetPropertyStr(c, g, "__jbenc");
    JSValue t = JS_Call(c, e, JS_UNDEFINED, 1, &r);
    JS_FreeValue(c, r);
    JS_FreeValue(c, e);
    JS_FreeValue(c, g);
    if (JS_IsException(t)) {
        int line;
        char file[512];
        char *m = excText(IVM, NULL, "<js>", &line, file, sizeof file);
        jdh__raw_fail(jb_fmt("JS: %s", m));
    }
    const char *ts = JS_ToCString(c, t);
    free(JLAST);
    JLAST = jb_strdup(ts ? ts : "n");
    if (ts) JS_FreeCString(c, ts);
    JS_FreeValue(c, t);
    o->s = JLAST;
}

const JdhLib *js_lib_find(const char *id) {
    if (!strcmp(id, "js")) {
        if (!INL.id) {
            static const char *nm[4] = {"exec", "eval", "set", "get"};
            for (int i = 0; i < 4; i++) {
                INLC[i].name = nm[i];
                INLC[i].call = jsInline;
                INLC[i].py = 1;
            }
            INLC[0].np = 1;
            INLC[0].p[0].t = JDH_T_STRING;
            INLC[0].npmin = 1;
            INLC[1].np = 1;
            INLC[1].p[0].t = JDH_T_STRING;
            INLC[1].npmin = 1;
            INLC[1].rt = JDH_T_ANY;
            INLC[2].np = 2;
            INLC[2].p[0].t = JDH_T_STRING;
            INLC[2].p[1].t = JDH_T_ANY;
            INLC[2].npmin = 2;
            INLC[3].np = 1;
            INLC[3].p[0].t = JDH_T_STRING;
            INLC[3].npmin = 1;
            INLC[3].rt = JDH_T_ANY;
            INL.id = "js";
            INL.cmds = INLC;
            INL.ncmds = 4;
        }
        return &INL;
    }
    if (strncmp(id, "js:", 3)) return NULL;
    for (int i = 0; i < NJMODS; i++)
        if (!strcmp(JMODS[i]->lib.id, id)) return &JMODS[i]->lib;
    const char *path = id + 3, *src = proj_text(path);
    if (!src) jb_fail("", 0, "Use js \"%s\": 프로젝트에 그 파일이 없습니다", path);
    JsMod *m = jb_calloc(sizeof(JsMod));
    m->path = jb_strdup(path);
    scanFns(m, src);
    m->lib.id = jb_in(id);
    m->lib.cmds = m->cmds;
    m->lib.ncmds = m->n;
    JMODS = jb_realloc(JMODS, sizeof(JsMod *) * (NJMODS + 1));
    JMODS[NJMODS++] = m;
    return &m->lib;
}

static void modLoad(JsMod *m) {
    if (m->vm) return;
    m->vm = vmNew();
    const char *src = proj_text(m->path);
    JSValue r;
    if (isModuleSrc(src)) {
        char *w = jb_fmt("import * as m from \"%s\"; globalThis.__jbmod = m;", m->path);
        r = JS_Eval(m->vm->cx, w, strlen(w), "<Use js>", JS_EVAL_TYPE_MODULE);
        free(w);
    } else r = JS_Eval(m->vm->cx, src, strlen(src), m->path, JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(r)) {
        int line;
        char file[512];
        char *t = excText(m->vm, NULL, m->path, &line, file, sizeof file);
        jb_fail(file, line, "JS: %s", t);
    }
    JS_FreeValue(m->vm->cx, r);
    pump(m->vm);
}

/* 실행이 시작될 때: 문법 오류 · 맨 위 코드 오류를 바로 */
void js_start(void) {
    for (int i = 0; i < NJMODS; i++) modLoad(JMODS[i]);
}

static char *argsJson(const JdhArg *a, int na) {
    size_t cap = 64, n = 1;
    char *b = jb_alloc(cap);
    b[0] = '[';
    for (int i = 0; i < na; i++) {
        const char *s = a[i].s && *a[i].s ? a[i].s : "null";
        size_t L = strlen(s);
        if (n + L + 4 >= cap) {
            cap = (n + L) * 2 + 16;
            b = jb_realloc(b, cap);
        }
        if (i) b[n++] = ',';
        memcpy(b + n, s, L);
        n += L;
    }
    b[n++] = ']';
    b[n] = 0;
    return b;
}

static void jsCall(const JdhArg *a, JdhArg *o) {
    const JdhCmd *cm = jdh__cmd();
    const char *id = jdh__cur();
    JsMod *m = NULL;
    for (int i = 0; i < NJMODS; i++)
        if (!strcmp(JMODS[i]->lib.id, id)) m = JMODS[i];
    if (!m) jdh__raw_fail(jb_strdup("JS: 라이브러리를 찾지 못했습니다"));
    modLoad(m);
    char *aj = argsJson(a, jdh__nargs());
    JSContext *c = m->vm->cx;
    JSValue g = JS_GetGlobalObject(c), f = JS_GetPropertyStr(c, g, "__jbcall");
    JSValue av[2] = {JS_NewString(c, cm->name), JS_NewString(c, aj)};
    free(aj);
    JSValue r = JS_Call(c, f, JS_UNDEFINED, 2, av);
    JS_FreeValue(c, av[0]);
    JS_FreeValue(c, av[1]);
    JS_FreeValue(c, f);
    JS_FreeValue(c, g);
    if (JS_IsException(r)) {
        int line;
        char file[512];
        char *t = excText(m->vm, NULL, m->path, &line, file, sizeof file);
        char *msg = jb_fmt("JS: %s (%s:%d)", t, file, line);
        free(t);
        jdh__raw_fail(msg);
    }
    const char *s = JS_ToCString(c, r);
    char *tag = jb_strdup(s ? s : "n");
    if (s) JS_FreeCString(c, s);
    JS_FreeValue(c, r);
    pump(m->vm);
    if (tag[0] == 'e') {
        char *msg = jb_fmt("JS: %s", tag + 1);
        free(tag);
        jdh__raw_fail(msg);
    }
    free(JLAST);
    JLAST = tag;
    if (cm->rt) o->s = tag;
}
#endif
