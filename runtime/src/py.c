/* Python 하위 언어 (조기 지원) — Use python call py;  ·  Use python "lib/x.py" call al;
 *   EXE = CPython 을 실행 파일과 같은 프로세스 안에서 돌림 (DLL 을 동적으로 불러옴 · 헤더 · 가져오기 라이브러리 없이 함수 몇 개만)
 *   HTML · APK (wasm) = HTML 안에 넣은 Pyodide (jbw.mjs 의 py_boot · py_op · py_put) — 도우미 코드 · 꼬리표는 같음
 *   · import jb = read_text · read_bytes (프로젝트 파일) · log · call ("별칭.함수" = Use 한 .jbl 의 함수)
 *   · lib/site/ = sys.path 폴더 (pip install --target lib/site · EXE = <이름>_data/site 에 풂 · wasm = Pyodide 의 /jb/site)
 *   · .py 파일 맨 위 단계의 def (이름이 _ 로 시작하지 않는 것) = 명령어 → 사용자 라이브러리 표 (JdhLib) 를 그때 만들어 검사 · 호출이 같은 길을 탐
 *   · 형식 힌트: 매개변수 int · float · str · bool = 그 형식 (검사) · 그 밖 / 없음 = 아무 값 (실행 때 JSON 으로)
 *                돌려주는 값 -> int · float · str · bool · list / dict / tuple (compound) · None (값 없음) · 없음 / 그 밖 = 아무 값
 *   · 값 주고받기 = 꼬리표 붙은 글자 (i 정수 · f 실수 · s 글자 · b 0/1 · n None · j JSON · d 바이트 16진수 · e 오류)
 *   · 파이썬 찾는 곳: JDH_PYHOME (jdh run = SDK 의 python) → <EXE 이름>_data/python (EXE 안에 묶인 것을 처음 실행 때 풂) → 실행 파일 옆 python/
 *     리눅스 · 맥: 같은 차례 (폴더 짜임 = tools/pybundle.py) → 없으면 그 PC 에 깔린 libpython3 · JDH_PYLIB = 직접 고른 것
 *   · JB 의 GIL 을 쥔 채로 부름 (C 하위 언어와 같음) · 파이썬 GIL 은 부를 때만 쥠 */
#include "rt.h"
#include "jdh_native.h"
#ifndef JB_WASM
#include <setjmp.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stddef.h>

typedef struct { char *path; JdhLib lib; JdhCmd *cmds; int n, cap; } PyMod;
static PyMod **MODS; static int NMODS;
static JdhLib INL; static JdhCmd INLC[4];
static int USED;   /* 검사 중 Use python 을 본 적 있음 */

static void pyCall(const JdhArg *a, JdhArg *o);
static void pyInline(const JdhArg *a, JdhArg *o);

/* ── 형식 힌트 ── */
static char *trim(char *s) { while (*s && isspace((unsigned char)*s)) s++; char *e = s + strlen(s); while (e > s && isspace((unsigned char)e[-1])) *--e = 0; if ((*s == '\'' || *s == '"') && e - s >= 2 && e[-1] == *s) { e[-1] = 0; s++; } return s; }
static int hintParam(char *h) {
    h = trim(h);
    if (!strcmp(h, "int")) return JDH_T_INT;
    if (!strcmp(h, "float")) return JDH_T_FLOAT;
    if (!strcmp(h, "str")) return JDH_T_STRING;
    if (!strcmp(h, "bool")) return JDH_T_BIT;
    if (!strcmp(h, "memoryview")) return JDH_T_BUF;   /* 공유 버퍼 (jaw.share) — 같은 메모리 */
    return JDH_T_ANY;
}
static int pre(const char *h, const char *p) { size_t n = strlen(p); return !strncmp(h, p, n) && (!h[n] || h[n] == '['); }
static int hintRet(char *h) {
    h = trim(h);
    if (!*h) return JDH_T_ANY;
    if (!strcmp(h, "None")) return 0;
    if (!strcmp(h, "int")) return JDH_T_INT;
    if (!strcmp(h, "float")) return JDH_T_FLOAT;
    if (!strcmp(h, "str")) return JDH_T_STRING;
    if (!strcmp(h, "bool")) return JDH_T_BIT;
    if (pre(h, "list") || pre(h, "List") || pre(h, "dict") || pre(h, "Dict") || pre(h, "tuple") || pre(h, "Tuple") || pre(h, "set") || pre(h, "Set")) return JDH_T_COMPOUND;
    return JDH_T_ANY;
}

/* ── def 읽기 (맨 위 단계만 · 여러 줄 매개변수 · 세 따옴표 문자열 안은 건너뜀) ── */
static const char *skipStr(const char *p) {   /* p = 따옴표 · 문자열 끝 다음을 돌려줌 (한 줄) */
    char q = *p; int tri = p[1] == q && p[2] == q;
    if (tri) { p += 3; while (*p && !(p[0] == q && p[1] == q && p[2] == q)) { if (*p == '\\' && p[1]) p++; p++; } return *p ? p + 3 : p; }
    p++; while (*p && *p != q && *p != '\n') { if (*p == '\\' && p[1]) p++; p++; } return *p == q ? p + 1 : p;
}
static void addCmd(PyMod *m, const char *name, int np, const int *pt, int npmin, int varg, int rt) {
    for (int i = 0; i < m->n; i++) if (!strcmp(m->cmds[i].name, name)) { memmove(&m->cmds[i], &m->cmds[i + 1], sizeof(JdhCmd) * (m->n - i - 1)); m->n--; break; }   /* 같은 이름 = 나중 것 */
    if (m->n == m->cap) { m->cap = m->cap ? m->cap * 2 : 16; m->cmds = jb_realloc(m->cmds, sizeof(JdhCmd) * m->cap); }
    JdhCmd *c = &m->cmds[m->n++]; memset(c, 0, sizeof *c);
    c->name = jb_strdup(name); c->np = np; for (int i = 0; i < np; i++) c->p[i].t = pt[i];
    c->call = pyCall; c->rt = rt; c->py = 1; c->npmin = npmin; c->varg = varg;
}
static void parseDef(PyMod *m, const char *h) {   /* h = "def 이름(…) -> 형식:" 한 덩어리 */
    while (isspace((unsigned char)*h)) h++;
    if (!strncmp(h, "async", 5)) return;   /* async def 는 부를 수 없음 */
    h += 3; while (isspace((unsigned char)*h)) h++;
    char name[128]; int k = 0; while ((isalnum((unsigned char)*h) || *h == '_' || (unsigned char)*h >= 0x80) && k < 127) name[k++] = *h++; name[k] = 0;
    if (!k || name[0] == '_' || !strcmp(name, "call")) return;
    while (isspace((unsigned char)*h)) h++; if (*h != '(') return; h++;
    /* 매개변수 — 깊이 0 의 쉼표로 나눔 */
    const char *s = h; int d = 0;
    int pt[8], np = 0, npmin = -1, varg = 0, kwonly = 0, more = 0;
    for (;;) {
        if (*h == '\'' || *h == '"') { h = skipStr(h); continue; }
        if (!*h) return;
        if (*h == '(' || *h == '[' || *h == '{') d++;
        else if ((*h == ')' || *h == ']' || *h == '}') && d > 0) d--;
        else if ((*h == ',' && !d) || (*h == ')' && !d)) {
            char *p = jb_fmt("%.*s", (int)(h - s), s), *q = trim(p);
            if (*q && strcmp(q, "/")) {
                if (!strcmp(q, "*")) kwonly = 1;
                else if (!strncmp(q, "**", 2)) {}
                else if (*q == '*') { varg = 1; kwonly = 1; }
                else if (!kwonly) {
                    /* 이름[: 힌트][= 기본값] */
                    char *eq = NULL, *co = NULL; int dd = 0;
                    for (char *r = q; *r; r++) { if (*r == '\'' || *r == '"') { r = (char *)skipStr(r) - 1; continue; } if (*r == '(' || *r == '[' || *r == '{') dd++; else if (*r == ')' || *r == ']' || *r == '}') dd--; else if (!dd && *r == ':' && !co && !eq) co = r; else if (!dd && *r == '=' && !eq && r[1] != '=') eq = r; }
                    if (eq) { *eq = 0; if (npmin < 0) npmin = np + more; }
                    int t = co ? (*co = 0, hintParam(co + 1)) : JDH_T_ANY;
                    if (np < 8) pt[np++] = t; else more++;
                }
            }
            free(p);
            if (*h == ')') { h++; break; }
            s = h + 1;
        }
        h++;
    }
    if (more) varg = 1;   /* 8개 넘는 매개변수는 아무 값으로 */
    if (npmin < 0) npmin = np;
    int rt = JDH_T_ANY;
    while (isspace((unsigned char)*h)) h++;
    if (h[0] == '-' && h[1] == '>') { char *r = jb_strdup(h + 2), *c = strrchr(r, ':'); if (c) *c = 0; rt = hintRet(r); free(r); }
    addCmd(m, name, np, pt, npmin, varg, rt);
}
static void scanDefs(PyMod *m, const char *src) {
    const char *p = src;
    while (*p) {
        const char *ls = p;
        if (!strncmp(ls, "def ", 4) || !strncmp(ls, "def\t", 4) || !strncmp(ls, "async def ", 10)) {   /* 머리 = 괄호가 닫히고 : 가 나올 때까지 (여러 줄) */
            const char *h = ls; int d = 0; char *buf = jb_alloc(1); size_t bn = 0;
            while (*h) {
                if (*h == '\'' || *h == '"') { const char *e = skipStr(h); buf = jb_realloc(buf, bn + (e - h) + 1); memcpy(buf + bn, h, e - h); bn += e - h; h = e; continue; }
                if (*h == '#') { while (*h && *h != '\n') h++; continue; }
                if (*h == '(' || *h == '[' || *h == '{') d++;
                else if (*h == ')' || *h == ']' || *h == '}') d--;
                char c = *h == '\n' || *h == '\r' || *h == '\\' ? ' ' : *h;
                buf = jb_realloc(buf, bn + 2); buf[bn++] = c;
                if (*h == ':' && d <= 0 && !(h[1] == '=')) { h++; break; }
                h++;
            }
            buf[bn] = 0; parseDef(m, buf); free(buf); p = h;
        }
        /* 이 줄의 나머지 (세 따옴표 문자열은 여러 줄을 건너뜀) */
        while (*p && *p != '\n') {
            if (*p == '#') { while (*p && *p != '\n') p++; break; }
            if (*p == '\'' || *p == '"') { p = skipStr(p); continue; }
            p++;
        }
        if (*p) p++;
    }
}

/* ── 검사기가 부름: 라이브러리 id ("python" · "py:경로") → 표 ── */
extern const char *proj_text(const char *path); extern const unsigned char *proj_bytes(const char *path, size_t *len);
const JdhLib *py_lib_find(const char *id) {
    if (strcmp(id, "python") && strncmp(id, "py:", 3)) return NULL;
    USED = 1;
    if (!strcmp(id, "python")) {
        if (!INL.id) {
            static const char *nm[4] = {"exec", "eval", "set", "get"};
            for (int i = 0; i < 4; i++) { INLC[i].name = nm[i]; INLC[i].call = pyInline; INLC[i].py = 1; }
            INLC[0].np = 1; INLC[0].p[0].t = JDH_T_STRING; INLC[0].npmin = 1;
            INLC[1].np = 1; INLC[1].p[0].t = JDH_T_STRING; INLC[1].npmin = 1; INLC[1].rt = JDH_T_ANY;
            INLC[2].np = 2; INLC[2].p[0].t = JDH_T_STRING; INLC[2].p[1].t = JDH_T_ANY; INLC[2].npmin = 2;
            INLC[3].np = 1; INLC[3].p[0].t = JDH_T_STRING; INLC[3].npmin = 1; INLC[3].rt = JDH_T_ANY;
            INL.id = "python"; INL.cmds = INLC; INL.ncmds = 4;
        }
        return &INL;
    }
    for (int i = 0; i < NMODS; i++) if (!strcmp(MODS[i]->lib.id, id)) return &MODS[i]->lib;
    const char *path = id + 3, *src = proj_text(path);
    if (!src) jb_fail("", 0, "Use python \"%s\": 프로젝트에 그 파일이 없습니다", path);
    PyMod *m = jb_calloc(sizeof(PyMod)); m->path = jb_strdup(path);
    scanDefs(m, src);
    m->lib.id = jb_in(id); m->lib.cmds = m->cmds; m->lib.ncmds = m->n;
    MODS = jb_realloc(MODS, sizeof(PyMod *) * (NMODS + 1)); MODS[NMODS++] = m;
    return &m->lib;
}

static const char *HELPER =
"import sys, os, json, types, importlib, importlib.abc, importlib.util\n"
"for _n in ('stdout', 'stderr'):\n"
"    _s = getattr(sys, _n, None)\n"
"    if _s is None:\n"
"        setattr(sys, _n, open(os.devnull, 'w', encoding='utf-8'))\n"
"    else:\n"
"        try: _s.reconfigure(encoding='utf-8', errors='replace', line_buffering=True)\n"
"        except Exception: pass\n"
"sys.dont_write_bytecode = True\n"
"_SRC = {}\n"
"_ROOTS = []\n"
"_MODS = {}\n"
"_NS = {'__name__': '__jb__', '__builtins__': __builtins__}\n"
"def _where(name):\n"
"    rel = name.replace('.', '/')\n"
"    for r in _ROOTS + ['', 'lib/']:\n"
"        for c in (r + rel + '.py', r + rel + '/__init__.py'):\n"
"            if c in _SRC: return c\n"
"    return None\n"
"class _Find(importlib.abc.MetaPathFinder, importlib.abc.Loader):\n"
"    def find_spec(self, name, path, target=None):\n"
"        p = _where(name)\n"
"        if p is None: return None\n"
"        return importlib.util.spec_from_loader(name, self, origin=p, is_package=p.endswith('/__init__.py'))\n"
"    def create_module(self, spec): return None\n"
"    def exec_module(self, m):\n"
"        p = m.__spec__.origin\n"
"        m.__file__ = p\n"
"        if p.endswith('/__init__.py'): m.__path__ = [p[:-12]]\n"
"        exec(compile(_SRC[p], p, 'exec'), m.__dict__)\n"
"sys.meta_path.append(_Find())\n"
"def _j(v):\n"
"    if v is None or isinstance(v, (bool, int, float, str)): return v\n"
"    if isinstance(v, (bytes, bytearray, memoryview)): return bytes(v).hex()\n"
"    if isinstance(v, dict): return [[k if isinstance(k, str) else str(k), _j(x)] for k, x in v.items()]\n"
"    if isinstance(v, (list, tuple, set, frozenset)): return [_j(x) for x in v]\n"
"    if hasattr(v, 'tolist'): return _j(v.tolist())\n"
"    if hasattr(v, '__float__'): return float(v)\n"
"    raise TypeError('JawBreaker 로 넘길 수 없는 값입니다: ' + type(v).__name__)\n"
"def _enc(v):\n"
"    if isinstance(v, bool): return 'b1' if v else 'b0'\n"
"    if isinstance(v, int): return 'i%d' % v\n"
"    if isinstance(v, float): return 'f' + repr(v)\n"
"    if isinstance(v, str): return 's' + v\n"
"    if v is None: return 'n'\n"
"    if isinstance(v, (bytes, bytearray, memoryview)): return 'd' + bytes(v).hex()\n"
"    if not hasattr(v, '__len__') and hasattr(v, 'item'): return _enc(v.item())\n"
"    return 'j' + json.dumps(_j(v), ensure_ascii=False)\n"
"_MV = {}\n"
"def _mv(a, n):\n"
"    k = (a, n)\n"
"    if k not in _MV:\n"
"        import ctypes\n"
"        _MV[k] = memoryview((ctypes.c_ubyte * n).from_address(a)).cast('B')\n"
"    return _MV[k]\n"
"def _hook(d):\n"
"    if '\\x01d' in d: return bytes.fromhex(d['\\x01d'])\n"
"    if '\\x01m' in d: return _mv(int(d['\\x01m'][0]), int(d['\\x01m'][1]))\n"
"    return d\n"
"def _dec(t):\n"
"    return json.loads(t, object_hook=_hook)\n"
"def _err(e):\n"
"    if type(e).__name__ == '_JawSend': return 'esendJaw 는 jaw.setup · sendto 로 실행한 파이썬 파일의 흐름 안에서만 씁니다 (JB 가 부른 파이썬 함수 안에서는 못 씀)'\n"
"    w = ''\n"
"    m = str(e)\n"
"    if isinstance(e, SyntaxError) and e.filename:\n"
"        w = ' (%s:%s)' % (e.filename, e.lineno); m = e.msg or ''\n"
"    else:\n"
"        tb = e.__traceback__\n"
"        while tb is not None:\n"
"            f = tb.tb_frame.f_code.co_filename\n"
"            if f in _SRC or f.startswith('<py.'): w = ' (%s:%d)' % (f, tb.tb_lineno)\n"
"            tb = tb.tb_next\n"
"    return 'e' + type(e).__name__ + (': ' + m if m else '') + w\n"
"def _modname(p):\n"
"    for r in _ROOTS + ['', 'lib/']:\n"
"        if p.startswith(r) and p.endswith('.py'):\n"
"            n = p[len(r):-3].replace('/', '.')\n"
"            if n.endswith('.__init__'): n = n[:-9]\n"
"            if all(x.isidentifier() for x in n.split('.')) and _where(n) == p: return n\n"
"    return None\n"
"_host = None\n"
"_jbm = types.ModuleType('jb')\n"
"_jbm.__doc__ = 'JawBreaker 와 주고받기 (read_text · read_bytes · log · call)'\n"
"def _read(path):\n"
"    r = _host('read', str(path))\n"
"    if isinstance(r, str): raise FileNotFoundError('프로젝트에 그 파일이 없습니다: ' + str(path))\n"
"    return r if isinstance(r, bytes) else bytes(r.to_py())\n"
"def _read_text(path, encoding='utf-8'): return _read(path).decode(encoding)\n"
"def _log(*a, sep=' ', end='\\n'): print(*a, sep=sep, end=end, flush=True)\n"
"def _call(name, *args):\n"
"    r = _host('call', str(name) + '\\x00' + json.dumps([_j(x) for x in args], ensure_ascii=False))\n"
"    if r[:1] == 'e': raise RuntimeError(r[1:])\n"
"    return _dec(r[1:])\n"
"_jbm.read_text = _read_text; _jbm.read_bytes = _read; _jbm.log = _log; _jbm.call = _call\n"
"sys.modules['jb'] = _jbm\n"
"class _JawSend(BaseException):\n"
"    def __init__(self, t): BaseException.__init__(self, t); self.target = t\n"
"def _hr(op, a):\n"
"    r = _host(op, a)\n"
"    if r[:1] == 'e': raise RuntimeError(r[1:])\n"
"    return r[1:]\n"
"def _setUpJaw(path): _hr('setup', str(path))\n"
"def _sendJaw(path): raise _JawSend(_hr('send', str(path)))\n"
"def _jawWait(ms=0): _hr('wait', repr(float(ms)))\n"
"def _jawVar(name):\n"
"    import ctypes\n"
"    k, r, c, a = _hr('var', str(name)).split(',')\n"
"    k, r, c, a = int(k), int(r), int(c), int(a)\n"
"    if k == 1: return ctypes.c_int32.from_address(a)\n"
"    if k == 2: return ctypes.c_double.from_address(a)\n"
"    if k == 3: return ctypes.c_bool.from_address(a)\n"
"    arr = (ctypes.c_double * (r * c)).from_address(a)\n"
"    try:\n"
"        import numpy\n"
"        return numpy.ctypeslib.as_array(arr).reshape(r, c)\n"
"    except ImportError:\n"
"        return memoryview(arr).cast('B').cast('d', (r, c))\n"
"def _jawHouse(size=65536):\n"
"    a, n = _hr('house', str(int(size))).split(',')\n"
"    return _mv(int(a), int(n))\n"
"class _JawCmd:\n"
"    __slots__ = ('_p',)\n"
"    def __init__(self, p): object.__setattr__(self, '_p', p)\n"
"    def __getattr__(self, n):\n"
"        if n.startswith('__'): raise AttributeError(n)\n"
"        return _JawCmd(self._p + '.' + n if self._p else n)\n"
"    def __call__(self, *args):\n"
"        r = _host('cmd', self._p + '\\x00' + json.dumps([_j(x) for x in args], ensure_ascii=False))\n"
"        if r[:1] == 'e': raise RuntimeError(r[1:])\n"
"        return None if r == 'n' else _dec(r[1:])\n"
"class _Jaw(_JawCmd):\n"
"    def use(self, lib, alias): _hr('use', str(lib) + '\\x00' + str(alias))\n"
"    def call(self, cmd, *args): return _JawCmd(str(cmd))(*args)\n"
"_jh = types.ModuleType('JawHelper')\n"
"_jh.__doc__ = 'JawBreaker 와 파일 주고받기 (setUpJaw · sendJaw · jawWait · jawVar · jawHouse)'\n"
"def _tmEnc(m, t):\n"
"    if t == 'string': return str(m)\n"
"    if t == 'bit': return '1' if m else '0'\n"
"    if t == 'int': return str(int(m))\n"
"    if t == 'float': return repr(float(m))\n"
"    return json.dumps(_j(m), ensure_ascii=False)\n"
"def _transmittToOther(i, m, t='string'): t = str(t); _hr('tmsend', str(i) + '\\x00' + _tmEnc(m, t) + '\\x00' + t)\n"
"def _isTransmitted(i): return _host('tmed', str(i)) == '1'\n"
"def _transmittType(i): return _host('tmty', str(i))\n"
"def _transmittContent(i, t=None):\n"
"    ty = _host('tmty', str(i)); s = _hr('tmcn', str(i) + '\\x00' + (str(t) if t else ''))\n"
"    if not ty or ty == 'string': return s\n"
"    if ty == 'int': return int(float(s))\n"
"    if ty == 'float': return float(s)\n"
"    if ty == 'bit': return float(s) != 0\n"
"    return json.loads(s)\n"
"_jh.setUpJaw = _setUpJaw; _jh.sendJaw = _sendJaw; _jh.jawWait = _jawWait; _jh.jawVar = _jawVar; _jh.jawHouse = _jawHouse; _jh.jaw = _Jaw('')\n"
"_jh.transmittToOther = _transmittToOther; _jh.isTransmitted = _isTransmitted; _jh.transmittContent = _transmittContent; _jh.transmittType = _transmittType\n"
"sys.modules['JawHelper'] = _jh\n"
"def _jb(op, a, b, c):\n"
"    try:\n"
"        if op == 'src': _SRC[a] = b.replace('\\r\\n', '\\n'); return 'n'\n"
"        if op == 'root':\n"
"            if a not in _ROOTS: _ROOTS.append(a)\n"
"            return 'n'\n"
"        if op == 'load':\n"
"            n = _modname(a)\n"
"            if n: _MODS[a] = importlib.import_module(n)\n"
"            else:\n"
"                m = types.ModuleType('_jb_' + ''.join(x if x.isalnum() else '_' for x in a[:-3]))\n"
"                m.__file__ = a; sys.modules[m.__name__] = m\n"
"                exec(compile(_SRC[a], a, 'exec'), m.__dict__); _MODS[a] = m\n"
"            return 'n'\n"
"        if op == 'call':\n"
"            f = getattr(_MODS[a], b, None)\n"
"            if not callable(f): return 'e' + b + ' 은(는) ' + a + ' 에서 부를 수 있는 함수가 아닙니다'\n"
"            return _enc(f(*_dec(c)))\n"
"        if op == 'flow':\n"
"            m = types.ModuleType('__main__'); m.__file__ = a; m.__dict__['__builtins__'] = __builtins__\n"
"            try:\n"
"                exec(compile(_SRC[a], a, 'exec'), m.__dict__)\n"
"            except _JawSend as s:\n"
"                return 's' + s.target\n"
"            return 'n'\n"
"        if op == 'path':\n"
"            if a not in sys.path: sys.path.insert(0, a)\n"
"            importlib.invalidate_caches(); return 'n'\n"
"        if op == 'exec': exec(compile(a, '<py.exec>', 'exec'), _NS); return 'n'\n"
"        if op == 'eval': return _enc(eval(compile(a, '<py.eval>', 'eval'), _NS))\n"
"        if op == 'set': _NS[a] = _dec(b)[0]; return 'n'\n"
"        if op == 'get':\n"
"            if a not in _NS: return 'e파이썬 변수 ' + repr(a) + ' 이(가) 없습니다 (py.exec 나 py.set 으로 먼저 만듭니다)'\n"
"            return _enc(_NS[a])\n"
"        return 'e모르는 일: ' + op\n"
"    except BaseException as e:\n"
"        return _err(e)\n"
"    finally:\n"
"        try: sys.stdout.flush(); sys.stderr.flush()\n"
"        except Exception: pass\n";

#ifdef JB_WASM
/* ── HTML · APK: HTML 안의 Pyodide (jbw.mjs) ── */
#define PYIMPORT(n) __attribute__((import_module("jbw"), import_name(n)))
PYIMPORT("py_boot") int jbw_py_boot(const char *helper);   /* 0 = 이 HTML 에 Pyodide 가 없음 */
PYIMPORT("py_op") char *jbw_py_op(const char *op, const char *a, const char *b, const char *c);   /* → jbw_alloc 한 꼬리표 글자 */
PYIMPORT("py_put") void jbw_py_put(const char *path, const unsigned char *b, int n);   /* Pyodide 의 파일 (lib/site) */
static char *pyOp(const char *op, const char *a, const char *b, const char *c) { return jbw_py_op(op, a ? a : "", b ? b : "", c ? c : ""); }
static void pyFail(const char *t) { jb_fail("", 0, "Python: %s", t); }
static int backendBoot(char **why) {
    if (jbw_py_boot(HELPER)) return 1;
    *why = jb_strdup("이 HTML 에는 파이썬 (Pyodide) 이 들어 있지 않습니다 — jdh build html (또는 apk) 로 다시 만듭니다"); return 0;
}
static char *siteDir(void) {
    int any = 0;
    for (int i = 0; i < P.nfiles; i++) {
        const char *p = P.files[i].path; if (strncmp(p, "lib/site/", 9)) continue;
        size_t n; const unsigned char *b = proj_bytes(p, &n); if (!b) continue;
        char *f = jb_fmt("/jb/site/%s", p + 9); jbw_py_put(f, b, (int)n); free(f); any = 1;
    }
    return any ? jb_strdup("/jb/site") : NULL;
}
/* jb.read_bytes (jbw.mjs 의 _host) — 프로젝트 파일 · 없으면 *len = -1 */
__attribute__((export_name("jbw_py_read"))) const unsigned char *jbw_py_read(const char *path, int *len) { size_t n = 0; const unsigned char *b = proj_bytes(path, &n); *len = b ? (int)n : -1; return b; }
#else

/* ── 파이썬 DLL ── */
#ifdef _WIN32
#include <windows.h>
#define DLSYM(h, n) (void *)GetProcAddress((HMODULE)(h), n)
#else
#include <dlfcn.h>
#include <dirent.h>
#define DLSYM(h, n) dlsym(h, n)
#endif
/* 같이 넣은 파이썬의 폴더 이름 · 파일 이름 (jdh.c 의 pyTargetDir 와 같음) */
#if defined(__APPLE__)
#define JB_PYSO "libpython3.13.dylib"
#if defined(__aarch64__)
#define JB_PYTARGET "mac-arm64"
#else
#define JB_PYTARGET "mac-x64"
#endif
#else
#define JB_PYSO "libpython3.13.so.1.0"
#if defined(__aarch64__)
#define JB_PYTARGET "linux-arm64"
#else
#define JB_PYTARGET "linux-x64"
#endif
#endif
typedef void *PyO;
static void (*pInit)(int); static void *(*pSave)(void); static int (*pEnsure)(void); static void (*pRelease)(int);
static PyO (*pAddMod)(const char *); static PyO (*pModDict)(PyO); static PyO (*pRun)(const char *, int, PyO, PyO, void *);
static PyO (*pGet)(PyO, const char *); static PyO (*pCallO)(PyO, PyO); static PyO (*pTupNew)(ptrdiff_t); static int (*pTupSet)(PyO, ptrdiff_t, PyO);
static PyO (*pStr)(const char *, ptrdiff_t); static const char *(*pUtf8)(PyO, ptrdiff_t *);   /* Py_ssize_t = 포인터 크기 (Windows 의 long 은 32비트) */ static void (*pDec)(PyO); static void (*pErrPrint)(void);
static PyO (*pTupGet)(PyO, ptrdiff_t); static PyO (*pBytes)(const char *, ptrdiff_t); static int (*pDictSet)(PyO, const char *, PyO);
typedef struct { const char *name; void *meth; int flags; const char *doc; } PyMDef;
static PyO (*pCFunc)(PyMDef *, PyO, PyO); static void (*pRestore)(void *);
static PyO FN;   /* 도우미 _jb(op, a, b, c) */

static char *pyOp(const char *op, const char *a, const char *b, const char *c) {   /* → malloc 한 꼬리표 글자 */
    const char *v[4] = {op, a ? a : "", b ? b : "", c ? c : ""};
    fflush(stdout); fflush(stderr);
    int g = pEnsure();
    PyO t = pTupNew(4);
    for (int i = 0; i < 4; i++) pTupSet(t, i, pStr(v[i], (ptrdiff_t)strlen(v[i])));
    PyO r = pCallO(FN, t); pDec(t);
    char *out;
    if (!r) { pErrPrint(); out = jb_strdup("e파이썬 도우미가 멈췄습니다"); }
    else { ptrdiff_t n = 0; const char *s = pUtf8(r, &n); if (!s) { pErrPrint(); out = jb_strdup("e돌려준 값을 읽지 못했습니다"); } else { out = jb_alloc(n + 1); memcpy(out, s, n); out[n] = 0; } pDec(r); }
    pRelease(g);
    return out;
}

static char *HOME;
#ifndef _WIN32
#include <sys/stat.h>
static int fileSize(const char *p, long long *sz) { struct stat st; if (stat(p, &st) || !S_ISREG(st.st_mode)) return 0; if (sz) *sz = st.st_size; return 1; }
static void mkdirs(const char *p) { char *d = jb_strdup(p); for (char *q = d + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(d, 0755); *q = '/'; } mkdir(d, 0755); free(d); }
static FILE *fopenU(const char *p, const char *m) { return fopen(p, m); }
#else
static wchar_t *W(const char *s) { int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0); wchar_t *w = jb_alloc(sizeof(wchar_t) * (n + 1)); MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n); return w; }
static int fileSize(const char *p, long long *sz) { wchar_t *w = W(p); WIN32_FILE_ATTRIBUTE_DATA a; int ok = GetFileAttributesExW(w, GetFileExInfoStandard, &a); free(w); if (ok && sz) *sz = ((long long)a.nFileSizeHigh << 32) | a.nFileSizeLow; return ok && !(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY); }
static void mkdirs(const char *p) { char *d = jb_strdup(p); for (char *q = d + 1; *q; q++) if (*q == '/' || *q == '\\') { char c = *q; *q = 0; wchar_t *w = W(d); CreateDirectoryW(w, NULL); free(w); *q = c; } wchar_t *w = W(d); CreateDirectoryW(w, NULL); free(w); free(d); }
static FILE *fopenU(const char *p, const char *m) { wchar_t *w = W(p), *wm = W(m); FILE *f = _wfopen(w, wm); free(w); free(wm); return f; }
#endif
static int sameFile(const char *p, const unsigned char *b, size_t n) {
    long long sz = -1; if (!fileSize(p, &sz) || sz != (long long)n) return 0;
    FILE *f = fopenU(p, "rb"); if (!f) return 0;
    static char t[65536]; size_t at = 0, r;
    while ((r = fread(t, 1, sizeof t, f)) > 0) { if (at + r > n || memcmp(b + at, t, r)) break; at += r; }
    fclose(f); return at == n && !r;
}
/* 프로젝트 파일 중 pre 로 시작하는 것 → dst/ (내용이 다른 것만 다시 씀 — 풀어 둔 것을 누가 고쳤으면 되돌아감) · 하나라도 있으면 1 */
static int unpackTo(const char *pre, const char *dst) {
    int any = 0; size_t pl = strlen(pre);
    for (int i = 0; i < P.nfiles; i++) {
        const char *p = P.files[i].path; if (strncmp(p, pre, pl)) continue;
        if (!any) { mkdirs(dst); any = 1; }
        char *f = jb_fmt("%s/%s", dst, p + pl);
        size_t n = 0; const unsigned char *b = proj_bytes(p, &n);
        if (b && !sameFile(f, b, n)) {
            char *dir = jb_strdup(f); char *sl = strrchr(dir, '/'); if (sl) { *sl = 0; mkdirs(dir); } free(dir);
#ifndef _WIN32
            remove(f);   /* 새 파일로 (불러온 적 있는 .dylib 를 제자리에서 고치면 맥의 서명 확인에 걸림) */
#endif
            FILE *o = b ? fopenU(f, "wb") : NULL; if (o) { fwrite(b, 1, n, o); fclose(o); }
        }
        free(f);
    }
    return any;
}
/* EXE 안에 묶인 파이썬 ("__python/…") → <EXE 이름>_data/python/ */
static char *unpackBundled(void) {
    char *dst = jb_fmt("%s/python", P.root);
    if (unpackTo("__python/", dst)) {
        for (int i = 0; i < P.nfiles; i++) if (!strncmp(P.files[i].path, "__python/", 9)) { free(P.files[i].text); P.files[i].text = jb_strdup(""); P.files[i].len = 0; }   /* 풀었으니 메모리에서 뺌 (수십 MB) */
        return dst;
    }
    free(dst);
    return NULL;
}
/* lib/site/ (pip install --target lib/site) → <EXE 이름>_data/site/ = sys.path */
static char *siteDir(void) {
    char *own = jb_fmt("%s/lib/site", P.root); long long z;   /* 폴더째 돌릴 때 (묶음 없이) = 그 폴더 그대로 */
    { char *probe = NULL; for (int i = 0; i < P.nfiles && !probe; i++) if (!strncmp(P.files[i].path, "lib/site/", 9)) probe = jb_fmt("%s/%s", P.root, P.files[i].path);
      if (probe) { int on = fileSize(probe, &z); free(probe); if (on) return own; } }
    free(own);
    char *dst = jb_fmt("%s/site", P.root);
    if (unpackTo("lib/site/", dst)) return dst;
    free(dst); return NULL;
}
/* JawHelper 의 엔진 쪽 */
static void gil_unlock_ms(double ms) { jdh_jaw_wait(ms); }
static PyO pyTag(char k, const char *v) { char *t = jb_fmt("%c%s", k, v); PyO o = pStr(t, (ptrdiff_t)strlen(t)); free(t); return o; }
static const char *flowPathPy(const char *raw) {   /* sendJaw 의 대상 (run.c 의 flowPath 와 같은 검사) — 넘어가기는 파이썬 예외로 */
    char *n = path_resolve(raw ? raw : "", "");
    if (!n || !proj_file(n)) { char sh[200]; snprintf(sh, sizeof sh, "%.180s", raw ? raw : ""); free(n); jb_fail("", 0, "sendJaw: 프로젝트에 '%s' 파일이 없습니다", sh); }
    const char *p = proj_file(n)->path; free(n);
    if (!rt_foreign_kind(p)) { size_t L = strlen(p); if (L < 3 || strcmp(p + L - 3, ".jb")) jb_fail("", 0, "sendJaw: .jb · .py · .c · .cpp 파일만 실행할 수 있습니다 (%s)", p);
    }
    if (rt_foreign_kind(p) ? !foreign_seen(p) : !task_by_path(p)) jb_fail("", 0, "sendJaw(\"%s\"): 검사 때 찾지 못한 파일입니다 — 경로를 따옴표 안의 글자 상수로 적어야 실행 전에 검사됩니다", p);
    return p;
}
/* jb 모듈이 부르는 엔진 쪽: _host("read", 경로) → bytes ("" = 없음) · _host("call", "이름\0[JSON]") → "j…" / "e…" */
extern char *jdh__call_safe(const char *fn, const char *args);
static PyO hostOps(const char *op, const char *a, ptrdiff_t an);
#ifndef JB_WASM
extern __thread jmp_buf *JB_CATCH; extern __thread char JB_CATCH_MSG[1024];
extern void jdh__save(void); extern void jdh__restore(void);
#endif
static PyO hostFn(PyO self, PyO args) {   /* JawHelper 의 엔진 쪽 — 엔진 오류는 "e…" (파이썬 쪽 _hr 이 RuntimeError 로 · 잡지 않으면 그 줄과 함께 게임 오류) */
    (void)self;
    ptrdiff_t on = 0, an = 0; const char *op = pUtf8(pTupGet(args, 0), &on), *a = pUtf8(pTupGet(args, 1), &an);
    if (!op || !a) return pStr("", 0);
    if (!strcmp(op, "wait")) return hostOps(op, a, an);   /* 파이썬 잠금을 놓은 채라 가로채지 않음 */
#ifdef JB_WASM
    return hostOps(op, a, an);   /* wasm = 엔진 오류는 JS 예외 (wasm.c) */
#else
    jmp_buf jb; jmp_buf *prev = JB_CATCH; JB_CATCH = &jb; jdh__save();
    if (setjmp(jb)) { JB_CATCH = prev; jdh__restore(); return pyTag('e', JB_CATCH_MSG); }
    PyO r = hostOps(op, a, an); JB_CATCH = prev; return r;
#endif
}
static PyO hostOps(const char *op, const char *a, ptrdiff_t an) {
    if (!strcmp(op, "setup")) { jdh_jaw_setup(a); return pStr("n", 1); }   /* JawHelper — 틀리면 jb_fail (파이썬 오류가 아니라 게임 오류) */
    if (!strcmp(op, "send")) { const char *p = flowPathPy(a); return pyTag('s', p); }
    if (!strcmp(op, "tmsend")) { const char *m = a + strlen(a) + 1; if (m > a + an) m = ""; const char *t = m + strlen(m) + 1; if (t > a + an) t = ""; jdh_jaw_transmit(a, m, t); return pStr("n", 1); }   /* 전송 */
    if (!strcmp(op, "tmed")) return pStr(jdh_jaw_tmed(a) ? "1" : "0", 1);
    if (!strcmp(op, "tmty")) { const char *r = jdh_jaw_tmty(a); return pStr(r, (ptrdiff_t)strlen(r)); }
    if (!strcmp(op, "tmcn")) { const char *w = a + strlen(a) + 1; if (w > a + an) w = ""; const char *r = jdh_jaw_tmcn(a, w); return pyTag('n', r); }
    if (!strcmp(op, "wait")) { void *ts = pSave(); gil_unlock_ms(strtod(a, NULL)); pRestore(ts); return pStr("n", 1); }   /* 파이썬 잠금을 먼저 놓고 (다른 흐름 · JB 가 파이썬을 부를 수 있게) */
    if (!strcmp(op, "var")) {
        extern int house_find(const char *, int *, int *, int *, void **); int ty, r, c; void *p;
        jdh_jaw_var(a, 0, 0, 0); house_find(a, &ty, &r, &c, &p);
        char b[96]; snprintf(b, sizeof b, "n%d,%d,%d,%.0f", ty == TY_INT ? 1 : ty == TY_FLOAT ? 2 : ty == TY_BIT ? 3 : 4, r, c, (double)(uintptr_t)p); return pStr(b, (ptrdiff_t)strlen(b));
    }
    if (!strcmp(op, "use")) { extern void jdh_jaw_use(const char *, const char *); const char *al = a + strlen(a) + 1; if (al > a + an) al = ""; jdh_jaw_use(a, al); return pStr("n", 1); }
    if (!strcmp(op, "cmd")) { extern char *jdh__jawcall_safe(const char *, const char *); const char *js = a + strlen(a) + 1; if (js > a + an) js = "[]"; char *r = jdh__jawcall_safe(a, js); PyO o = pStr(r, (ptrdiff_t)strlen(r)); free(r); return o; }
    if (!strcmp(op, "house")) { int n = 0; void *p = jdh_jaw_house(atoi(a), &n); char b[64]; snprintf(b, sizeof b, "n%.0f,%d", (double)(uintptr_t)p, n); return pStr(b, (ptrdiff_t)strlen(b)); }
    if (!strcmp(op, "read")) { size_t n = 0; const unsigned char *b = proj_bytes(a, &n); return b ? pBytes((const char *)b, (ptrdiff_t)n) : pStr("", 0); }
    const char *js = a + strlen(a) + 1; if (js > a + an) js = "[]";
    char *r = jdh__call_safe(a, js); PyO o = pStr(r, (ptrdiff_t)strlen(r)); free(r); return o;
}
static PyMDef HOSTDEF = {"_host", (void *)hostFn, 1 /* METH_VARARGS */, NULL};
static void *openLib(char **why) {
    const char *h = getenv("JDH_PYHOME");
    if (h && *h) HOME = jb_strdup(h);
    else HOME = unpackBundled();
#ifdef _WIN32
    if (!HOME) {   /* 실행 파일 옆 python/ */
        wchar_t me[MAX_PATH]; GetModuleFileNameW(NULL, me, MAX_PATH); wchar_t *s = wcsrchr(me, L'\\'); if (s) *s = 0;
        char u[MAX_PATH * 3]; WideCharToMultiByte(CP_UTF8, 0, me, -1, u, sizeof u, NULL, NULL); HOME = jb_fmt("%s/python", u);
    }
    for (char *q = HOME; *q; q++) if (*q == '/') *q = '\\';
    char *pat = jb_fmt("%s\\python3*.dll", HOME); wchar_t *wp = W(pat); WIN32_FIND_DATAW fd; HANDLE fh = FindFirstFileW(wp, &fd); free(wp); free(pat);
    wchar_t best[MAX_PATH] = L"";
    if (fh != INVALID_HANDLE_VALUE) { do { if (wcslen(fd.cFileName) > wcslen(L"python3.dll") && wcslen(fd.cFileName) > wcslen(best)) wcscpy(best, fd.cFileName); } while (FindNextFileW(fh, &fd)); FindClose(fh); }
    if (!*best) { *why = jb_fmt("파이썬을 찾지 못했습니다 (%s 에 python3XX.dll 이 없습니다)", HOME); return NULL; }
    { char *e = jb_fmt("PYTHONHOME=%s", HOME); _putenv(e); free(e); }   /* DLL 을 불러오기 전에 (파이썬의 C 런타임이 처음 읽는 환경) */
    _putenv("PYTHONUTF8=1"); _putenv("PYTHONIOENCODING=utf-8"); _putenv("PYTHONDONTWRITEBYTECODE=1");
    wchar_t *wh = W(HOME); SetDllDirectoryW(wh);
    wchar_t full[MAX_PATH * 2]; swprintf(full, MAX_PATH * 2, L"%ls\\%ls", wh, best); free(wh);
    HMODULE m = LoadLibraryExW(full, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!m) { *why = jb_fmt("파이썬 DLL 을 불러오지 못했습니다 (오류 %lu)", GetLastError()); return NULL; }
    return m;
#else
    const char *lib = getenv("JDH_PYLIB"); void *m = NULL;
    if (lib && *lib) m = dlopen(lib, RTLD_NOW | RTLD_GLOBAL);
    if (HOME && !m) {   /* 같이 넣은 파이썬 (tools/pybundle.py): <HOME>/common = 표준 라이브러리 · <HOME>/<대상> = 이 OS · CPU 의 것 */
        char *so = jb_fmt("%s/" JB_PYTARGET "/lib/" JB_PYSO, HOME);
        if (fileSize(so, NULL)) {
            m = dlopen(so, RTLD_NOW | RTLD_GLOBAL);
            if (!m) { *why = jb_fmt("같이 넣은 파이썬을 불러오지 못했습니다 (%s)", dlerror()); return NULL; }
            char *h2 = jb_fmt("%s/common:%s/" JB_PYTARGET, HOME, HOME); free(HOME); HOME = h2;
        }
        free(so);
    }
    static const char *names[] = {"libpython3.so", "libpython3.14.so.1.0", "libpython3.13.so.1.0", "libpython3.12.so.1.0", "libpython3.11.so.1.0", "libpython3.10.so.1.0", NULL};
    for (int i = 0; !m && names[i]; i++) m = dlopen(names[i], RTLD_NOW | RTLD_GLOBAL);
#ifdef __APPLE__
    /* macOS: python.org 설치본 (Python.framework) · Homebrew (Apple 실리콘 /opt/homebrew · 인텔 /usr/local) */
    for (int v = 14; !m && v >= 10; v--) {
        const char *pre[] = {"/Library/Frameworks/Python.framework/Versions/3.%d/Python",
                             "/opt/homebrew/opt/python@3.%d/Frameworks/Python.framework/Versions/3.%d/Python",
                             "/usr/local/opt/python@3.%d/Frameworks/Python.framework/Versions/3.%d/Python",
                             "/opt/homebrew/lib/libpython3.%d.dylib", "/usr/local/lib/libpython3.%d.dylib", NULL};
        for (int k = 0; !m && pre[k]; k++) { char *f = jb_fmt(pre[k], v, v); m = dlopen(f, RTLD_NOW | RTLD_GLOBAL); free(f); }
    }
#endif
    if (!m) { *why = jb_fmt("파이썬을 찾지 못했습니다 (libpython3 · JDH_PYLIB)"); return NULL; }
    return m;
#endif
}
#ifndef _WIN32
/* jawbreaker --python <인자…>: 같이 넣은 파이썬을 보통의 python 처럼 (jdh run 이 파이썬 서버를 돌릴 때 · JDH_PYHOME = sdk/python-unix) */
int py_main(int argc, char **argv) {
    char *why = NULL; void *m = openLib(&why);
    int (*bm)(int, char **) = m ? (int (*)(int, char **))DLSYM(m, "Py_BytesMain") : NULL;
    if (!bm) { fprintf(stderr, "%s\n", why ? why : "파이썬을 불러오지 못했습니다"); return 96; }
    if (HOME) { setenv("PYTHONHOME", HOME, 1); setenv("PYTHONNOUSERSITE", "1", 1); unsetenv("PYTHONPATH"); }
    return bm(argc, argv);
}
#endif
static void pyFail(const char *t) { jb_fail("", 0, "Python: %s", t); }
static int backendBoot(char **why) {
    void *m = openLib(why);
    if (!m) return 0;
#define S(v, n) do { *(void **)&v = DLSYM(m, n); if (!v) pyFail("파이썬 함수 " n " 이(가) 없습니다 (3.8 이상이 필요합니다)"); } while (0)
    S(pInit, "Py_InitializeEx"); S(pSave, "PyEval_SaveThread"); S(pEnsure, "PyGILState_Ensure"); S(pRelease, "PyGILState_Release");
    S(pAddMod, "PyImport_AddModule"); S(pModDict, "PyModule_GetDict"); S(pRun, "PyRun_StringFlags"); S(pGet, "PyDict_GetItemString");
    S(pCallO, "PyObject_CallObject"); S(pTupNew, "PyTuple_New"); S(pTupSet, "PyTuple_SetItem"); S(pStr, "PyUnicode_FromStringAndSize");
    S(pUtf8, "PyUnicode_AsUTF8AndSize"); S(pDec, "Py_DecRef"); S(pErrPrint, "PyErr_Print");
    S(pTupGet, "PyTuple_GetItem"); S(pBytes, "PyBytes_FromStringAndSize"); S(pDictSet, "PyDict_SetItemString"); S(pCFunc, "PyCFunction_NewEx"); S(pRestore, "PyEval_RestoreThread");
#undef S
#ifndef _WIN32
    setenv("PYTHONUTF8", "1", 1); setenv("PYTHONIOENCODING", "utf-8", 1); setenv("PYTHONDONTWRITEBYTECODE", "1", 1);
#endif
#ifndef _WIN32
    char *oh = getenv("PYTHONHOME"), *op = getenv("PYTHONPATH"), *on = getenv("PYTHONNOUSERSITE"); oh = oh ? jb_strdup(oh) : NULL; op = op ? jb_strdup(op) : NULL;
    if (HOME) { setenv("PYTHONHOME", HOME, 1); unsetenv("PYTHONPATH"); setenv("PYTHONNOUSERSITE", "1", 1); }   /* 그 PC 사용자의 꾸러미 (~/.local) 가 섞이지 않게 */
    pInit(0);
    if (HOME) {   /* 게임이 띄우는 다른 프로그램 (zer.spawn · subprocess 의 python3 등) 은 제 파이썬을 쓰게 되돌림 (os.environ 도) */
        PyO d0 = pModDict(pAddMod("__main__")), r0 = pRun(on ? "import os\nos.environ.pop('PYTHONHOME', None)\n" : "import os\nos.environ.pop('PYTHONHOME', None)\nos.environ.pop('PYTHONNOUSERSITE', None)\n", 257, d0, d0, NULL);
        if (r0) pDec(r0); else pErrPrint();
        if (oh) setenv("PYTHONHOME", oh, 1); else unsetenv("PYTHONHOME");
        if (op) setenv("PYTHONPATH", op, 1);
        if (!on) unsetenv("PYTHONNOUSERSITE");
    }
    free(oh); free(op);
#else
    pInit(0);
#endif
    PyO d = pModDict(pAddMod("__main__"));
    PyO r = pRun(HELPER, 257 /* Py_file_input */, d, d, NULL);
    if (!r) { pErrPrint(); pyFail("도우미 코드를 돌리지 못했습니다 (표준 라이브러리가 없을 수 있습니다)"); }
    pDec(r);
    FN = pGet(d, "_jb");   /* 빌린 참조 — __main__ 이 살아 있는 동안 */
    { PyO h = pCFunc(&HOSTDEF, NULL, NULL); if (h) { pDictSet(d, "_host", h); pDec(h); } }
    pSave();   /* 파이썬 GIL 을 놓음 (부를 때마다 PyGILState_Ensure) */
    return 1;
}
#endif

static int READY;
static void pyEnsure(void) {
    if (READY) return;
    char *why = NULL;
    if (!backendBoot(&why)) pyFail(why);
    READY = 1;
    /* 프로젝트의 .py 전부 (import 용) */
    for (int i = 0; i < P.nfiles; i++) {
        const char *p = P.files[i].path; size_t L = strlen(p);
        if (L < 3 || strcmp(p + L - 3, ".py") || !strncmp(p, "__python/", 9) || !strncmp(p, "lib/site/", 9)) continue;
        const char *t = proj_text(p); if (!t) continue;
        free(pyOp("src", p, t, ""));
    }
    for (int i = 0; i < NMODS; i++) { const char *p = MODS[i]->path, *s = strrchr(p, '/'); char *dir = s ? jb_fmt("%.*s", (int)(s - p + 1), p) : jb_strdup(""); free(pyOp("root", dir, "", "")); free(dir); }
    char *sd = siteDir(); if (sd) { free(pyOp("path", sd, "", "")); free(sd); }
}
/* 실행이 시작될 때: 쓰는 .py 를 미리 불러 문법 오류 · 맨 위 코드 오류를 바로 알림 */
void py_start(void) {
    if (!USED) return;
    pyEnsure();
    for (int i = 0; i < NMODS; i++) {
        char *r = pyOp("load", MODS[i]->path, "", "");
        if (r[0] == 'e') {   /* 끝의 " (파일:줄)" 을 오류 자리로 */
            char *m = r + 1, *o = strrchr(m, '('); int ln = 0; char file[512] = "";
            if (o && o > m && o[-1] == ' ' && r[strlen(r) - 1] == ')') { char *c = strrchr(o, ':'); if (c && sscanf(c + 1, "%d", &ln) == 1 && c - o - 1 < (int)sizeof file) { memcpy(file, o + 1, c - o - 1); file[c - o - 1] = 0; o[-1] = 0; } }
            jb_fail(*file ? file : MODS[i]->path, ln, "Python: %s", m);
        }
        free(r);
    }
}


/* 파이썬 파일을 흐름으로 (jaw.setup · sendto · setUpJaw · sendJaw · 시작 파일) — 파일 맨 위부터 · sendJaw 면 그 경로 */
const char *py_flow(const char *path) {
    pyEnsure();
    char *r = pyOp("flow", path, "", "");
    if (r[0] == 's') { const char *p = jb_in(r + 1); free(r); return p; }
    if (r[0] == 'e') {
        char *m = r + 1, *o = strrchr(m, '('); int ln = 0; char file[512] = "";
        if (o && o > m && o[-1] == ' ' && r[strlen(r) - 1] == ')') { char *c = strrchr(o, ':'); if (c && sscanf(c + 1, "%d", &ln) == 1 && c - o - 1 < (int)sizeof file) { memcpy(file, o + 1, c - o - 1); file[c - o - 1] = 0; o[-1] = 0; } }
        jb_fail(*file ? file : path, ln, "Python: %s", m);
    }
    free(r); return NULL;
}
/* ── 인자 → JSON · 돌려받은 꼬리표 → JdhArg ── */
static void jstr(char **b, size_t *n, size_t *cap, const char *s) {
#define PUTC(c) do { if (*n + 8 >= *cap) { *cap = *cap * 2 + 64; *b = jb_realloc(*b, *cap); } (*b)[(*n)++] = (c); } while (0)
    PUTC('"');
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p == '"' || *p == '\\') { PUTC('\\'); PUTC(*p); }
        else if (*p < 0x20) { char h[8]; snprintf(h, sizeof h, "\\u%04x", *p); for (char *q = h; *q; q++) PUTC(*q); }
        else PUTC(*p);
    }
    PUTC('"');
}
static void jraw(char **b, size_t *n, size_t *cap, const char *s) { for (; *s; s++) PUTC(*s); }
#undef PUTC
extern const char *jdh__cur(void); extern const JdhCmd *jdh__cmd(void); extern int jdh__nargs(void); extern void jdh__raw_fail(const char *text);
static char *argsJson(const JdhCmd *cm, const JdhArg *a, int na) {
    size_t n = 0, cap = 128; char *b = jb_alloc(cap); jraw(&b, &n, &cap, "[");
    for (int i = 0; i < na; i++) {
        if (i) jraw(&b, &n, &cap, ",");
        int t = i < cm->np ? cm->p[i].t : JDH_T_ANY; char nb[64];
        if (t == JDH_T_INT) { snprintf(nb, sizeof nb, "%d", a[i].i); jraw(&b, &n, &cap, nb); }
        else if (t == JDH_T_BIT) jraw(&b, &n, &cap, a[i].i ? "true" : "false");
        else if (t == JDH_T_FLOAT) { double d = a[i].d; if (!isfinite(d)) snprintf(nb, sizeof nb, "%s", d != d ? "NaN" : d > 0 ? "Infinity" : "-Infinity"); else { snprintf(nb, sizeof nb, "%.17g", d); if (!strpbrk(nb, ".eE")) strcat(nb, ".0"); } jraw(&b, &n, &cap, nb); }
        else if (t == JDH_T_STRING) jstr(&b, &n, &cap, a[i].s ? a[i].s : "");
        else jraw(&b, &n, &cap, a[i].s && *a[i].s ? a[i].s : "null");   /* ANY · COMPOUND = 이미 JSON */
    }
    jraw(&b, &n, &cap, "]"); b[n] = 0; return b;
}
static char *LAST;   /* 돌려준 글자 (다음 부름까지 · JB 의 GIL 이 지켜 줌) */
static const char *tyKo(char c) { return c == 'i' ? "int" : c == 'f' ? "float" : c == 's' ? "str" : c == 'b' ? "bool" : c == 'n' ? "None" : c == 'd' ? "bytes" : "list / dict"; }
static void toOut(const JdhCmd *cm, char *r, JdhArg *o) {
    if (r[0] == 'e') { char *t = jb_fmt("Python: %s", r + 1); free(r); jdh__raw_fail(t); }
    free(LAST); LAST = r; int rt = cm->rt; char k = r[0]; const char *v = r + 1;
    if (!rt) return;
    if (rt == JDH_T_ANY) { o->s = r; return; }
    if (rt == JDH_T_STRING) { if (k == 's') o->s = v; else if (k == 'n') o->s = ""; else goto bad; return; }
    if (rt == JDH_T_COMPOUND) {
        if (k == 'j') { o->s = v; return; }
        if (k == 'n') { o->s = ""; return; }
        size_t n = 0, cap = 64; char *b = jb_alloc(cap);
        if (k == 's') jstr(&b, &n, &cap, v); else if (k == 'b') jraw(&b, &n, &cap, v[0] == '1' ? "true" : "false"); else if (k == 'd') jstr(&b, &n, &cap, v); else jraw(&b, &n, &cap, v);
        b[n] = 0; free(LAST); LAST = b; o->s = b; return;
    }
    if (k == 'n') { o->i = 0; o->d = 0; return; }
    if (k != 'i' && k != 'f' && k != 'b') goto bad;
    double d = k == 'b' ? (v[0] == '1') : strtod(v, NULL);
    if (rt == JDH_T_FLOAT) o->d = d; else if (rt == JDH_T_BIT) o->i = d != 0; else o->i = d != d ? 0 : d >= 2147483647.0 ? 2147483647 : d <= -2147483648.0 ? (-2147483647 - 1) : (int)d;
    return;
bad:;
    char *t = jb_fmt("Python 함수 '%s' 은(는) %s 를 돌려준다고 적혀 있는데 %s 를 돌려주었습니다", cm->name, rt == JDH_T_STRING ? "str" : rt == JDH_T_COMPOUND ? "list / dict" : rt == JDH_T_FLOAT ? "float" : rt == JDH_T_BIT ? "bool" : "int", tyKo(k));
    jdh__raw_fail(t);
}
static void pyCall(const JdhArg *a, JdhArg *o) {
    pyEnsure();
    const JdhCmd *cm = jdh__cmd(); const char *id = jdh__cur();
    char *aj = argsJson(cm, a, jdh__nargs());
    char *r = pyOp("call", id + 3, cm->name, aj); free(aj);
    toOut(cm, r, o);
}
static void pyInline(const JdhArg *a, JdhArg *o) {
    pyEnsure();
    const JdhCmd *cm = jdh__cmd(); char *r;
    if (!strcmp(cm->name, "set")) { char *v = jb_fmt("[%s]", a[1].s && *a[1].s ? a[1].s : "null"); r = pyOp("set", a[0].s, v, ""); free(v); }
    else r = pyOp(cm->name, a[0].s, "", "");
    toOut(cm, r, o);
}
