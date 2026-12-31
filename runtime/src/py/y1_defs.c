/* y1_defs.c — 함수 정의 훑기 · 라이브러리 찾기
 * py.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include "../rt.h"
#include "../jdh_native.h"
#ifndef JB_WASM
#include <setjmp.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stddef.h>

typedef struct {
    char *path;
    JdhLib lib;
    JdhCmd *cmds;
    int n, cap;
} PyMod;

static PyMod **MODS;
static int NMODS;
static JdhLib INL;
static JdhCmd INLC[4];
static int USED; /* 검사 중 Use python 을 본 적 있음 */

static void pyCall(const JdhArg *a, JdhArg *o);
static void pyInline(const JdhArg *a, JdhArg *o);

/* ── 형식 힌트 ── */
static char *trim(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    if ((*s == '\'' || *s == '"') && e - s >= 2 && e[-1] == *s) {
        e[-1] = 0;
        s++;
    }
    return s;
}

static int hintParam(char *h) {
    h = trim(h);
    if (!strcmp(h, "int")) return JDH_T_INT;
    if (!strcmp(h, "float")) return JDH_T_FLOAT;
    if (!strcmp(h, "str")) return JDH_T_STRING;
    if (!strcmp(h, "bool")) return JDH_T_BIT;
    if (!strcmp(h, "memoryview")) return JDH_T_BUF; /* 공유 버퍼 (jaw.share) — 같은 메모리 */
    return JDH_T_ANY;
}

static int pre(const char *h, const char *p) {
    size_t n = strlen(p);
    return !strncmp(h, p, n) && (!h[n] || h[n] == '[');
}

static int hintRet(char *h) {
    h = trim(h);
    if (!*h) return JDH_T_ANY;
    if (!strcmp(h, "None")) return 0;
    if (!strcmp(h, "int")) return JDH_T_INT;
    if (!strcmp(h, "float")) return JDH_T_FLOAT;
    if (!strcmp(h, "str")) return JDH_T_STRING;
    if (!strcmp(h, "bool")) return JDH_T_BIT;
    if (pre(h, "list") || pre(h, "List") || pre(h, "dict") || pre(h, "Dict") || pre(h, "tuple") || pre(h, "Tuple") ||
        pre(h, "set") || pre(h, "Set"))
        return JDH_T_COMPOUND;
    return JDH_T_ANY;
}

/* ── def 읽기 (맨 위 단계만 · 여러 줄 매개변수 · 세 따옴표 문자열 안은 건너뜀) ── */
static const char *skipStr(const char *p) { /* p = 따옴표 · 문자열 끝 다음을 돌려줌 (한 줄) */
    char q = *p;
    int tri = p[1] == q && p[2] == q;
    if (tri) {
        p += 3;
        while (*p && !(p[0] == q && p[1] == q && p[2] == q)) {
            if (*p == '\\' && p[1]) p++;
            p++;
        }
        return *p ? p + 3 : p;
    }
    p++;
    while (*p && *p != q && *p != '\n') {
        if (*p == '\\' && p[1]) p++;
        p++;
    }
    return *p == q ? p + 1 : p;
}

static void addCmd(PyMod *m, const char *name, int np, const int *pt, int npmin, int varg, int rt) {
    /* 같은 이름 = 나중 것 */
    for (int i = 0; i < m->n; i++)
        if (!strcmp(m->cmds[i].name, name)) {
            memmove(&m->cmds[i], &m->cmds[i + 1], sizeof(JdhCmd) * (m->n - i - 1));
            m->n--;
            break;
        }
    if (m->n == m->cap) {
        m->cap = m->cap ? m->cap * 2 : 16;
        m->cmds = jb_realloc(m->cmds, sizeof(JdhCmd) * m->cap);
    }
    JdhCmd *c = &m->cmds[m->n++];
    memset(c, 0, sizeof *c);
    c->name = jb_strdup(name);
    c->np = np;
    for (int i = 0; i < np; i++) c->p[i].t = pt[i];
    c->call = pyCall;
    c->rt = rt;
    c->py = 1;
    c->npmin = npmin;
    c->varg = varg;
}

static void parseDef(PyMod *m, const char *h) { /* h = "def 이름(…) -> 형식:" 한 덩어리 */
    while (isspace((unsigned char)*h)) h++;
    if (!strncmp(h, "async", 5)) return; /* async def 는 부를 수 없음 */
    h += 3;
    while (isspace((unsigned char)*h)) h++;
    char name[128];
    int k = 0;
    while ((isalnum((unsigned char)*h) || *h == '_' || (unsigned char)*h >= 0x80) && k < 127) name[k++] = *h++;
    name[k] = 0;
    if (!k || name[0] == '_' || !strcmp(name, "call")) return;
    while (isspace((unsigned char)*h)) h++;
    if (*h != '(') return;
    h++;
    /* 매개변수 — 깊이 0 의 쉼표로 나눔 */
    const char *s = h;
    int d = 0;
    int pt[8], np = 0, npmin = -1, varg = 0, kwonly = 0, more = 0;
    for (;;) {
        if (*h == '\'' || *h == '"') {
            h = skipStr(h);
            continue;
        }
        if (!*h) return;
        if (*h == '(' || *h == '[' || *h == '{') d++;
        else if ((*h == ')' || *h == ']' || *h == '}') && d > 0) d--;
        else if ((*h == ',' && !d) || (*h == ')' && !d)) {
            char *p = jb_fmt("%.*s", (int)(h - s), s), *q = trim(p);
            if (*q && strcmp(q, "/")) {
                if (!strcmp(q, "*")) kwonly = 1;
                else if (!strncmp(q, "**", 2)) {
                } else if (*q == '*') {
                    varg = 1;
                    kwonly = 1;
                } else if (!kwonly) {
                    /* 이름[: 힌트][= 기본값] */
                    char *eq = NULL, *co = NULL;
                    int dd = 0;
                    for (char *r = q; *r; r++) {
                        if (*r == '\'' || *r == '"') {
                            r = (char *)skipStr(r) - 1;
                            continue;
                        }
                        if (*r == '(' || *r == '[' || *r == '{') dd++;
                        else if (*r == ')' || *r == ']' || *r == '}') dd--;
                        else if (!dd && *r == ':' && !co && !eq) co = r;
                        else if (!dd && *r == '=' && !eq && r[1] != '=') eq = r;
                    }
                    if (eq) {
                        *eq = 0;
                        if (npmin < 0) npmin = np + more;
                    }
                    int t = co ? (*co = 0, hintParam(co + 1)) : JDH_T_ANY;
                    if (np < 8) pt[np++] = t;
                    else more++;
                }
            }
            free(p);
            if (*h == ')') {
                h++;
                break;
            }
            s = h + 1;
        }
        h++;
    }
    if (more) varg = 1; /* 8개 넘는 매개변수는 아무 값으로 */
    if (npmin < 0) npmin = np;
    int rt = JDH_T_ANY;
    while (isspace((unsigned char)*h)) h++;
    if (h[0] == '-' && h[1] == '>') {
        char *r = jb_strdup(h + 2), *c = strrchr(r, ':');
        if (c) *c = 0;
        rt = hintRet(r);
        free(r);
    }
    addCmd(m, name, np, pt, npmin, varg, rt);
}

static void scanDefs(PyMod *m, const char *src) {
    const char *p = src;
    while (*p) {
        const char *ls = p;
        /* 머리 = 괄호가 닫히고 : 가 나올 때까지 (여러 줄) */
        if (!strncmp(ls, "def ", 4) || !strncmp(ls, "def\t", 4) || !strncmp(ls, "async def ", 10)) {
            const char *h = ls;
            int d = 0;
            char *buf = jb_alloc(1);
            size_t bn = 0;
            while (*h) {
                if (*h == '\'' || *h == '"') {
                    const char *e = skipStr(h);
                    buf = jb_realloc(buf, bn + (e - h) + 1);
                    memcpy(buf + bn, h, e - h);
                    bn += e - h;
                    h = e;
                    continue;
                }
                if (*h == '#') {
                    while (*h && *h != '\n') h++;
                    continue;
                }
                if (*h == '(' || *h == '[' || *h == '{') d++;
                else if (*h == ')' || *h == ']' || *h == '}') d--;
                char c = *h == '\n' || *h == '\r' || *h == '\\' ? ' ' : *h;
                buf = jb_realloc(buf, bn + 2);
                buf[bn++] = c;
                if (*h == ':' && d <= 0 && !(h[1] == '=')) {
                    h++;
                    break;
                }
                h++;
            }
            buf[bn] = 0;
            parseDef(m, buf);
            free(buf);
            p = h;
        }
        /* 이 줄의 나머지 (세 따옴표 문자열은 여러 줄을 건너뜀) */
        while (*p && *p != '\n') {
            if (*p == '#') {
                while (*p && *p != '\n') p++;
                break;
            }
            if (*p == '\'' || *p == '"') {
                p = skipStr(p);
                continue;
            }
            p++;
        }
        if (*p) p++;
    }
}

/* ── 검사기가 부름: 라이브러리 id ("python" · "py:경로") → 표 ── */
extern const char *proj_text(const char *path);
extern const unsigned char *proj_bytes(const char *path, size_t *len);

const JdhLib *py_lib_find(const char *id) {
    if (strcmp(id, "python") && strncmp(id, "py:", 3)) return NULL;
    USED = 1;
    if (!strcmp(id, "python")) {
        if (!INL.id) {
            static const char *nm[4] = {"exec", "eval", "set", "get"};
            for (int i = 0; i < 4; i++) {
                INLC[i].name = nm[i];
                INLC[i].call = pyInline;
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
            INL.id = "python";
            INL.cmds = INLC;
            INL.ncmds = 4;
        }
        return &INL;
    }
    for (int i = 0; i < NMODS; i++)
        if (!strcmp(MODS[i]->lib.id, id)) return &MODS[i]->lib;
    const char *path = id + 3, *src = proj_text(path);
    if (!src) jb_fail("", 0, "Use python \"%s\": 프로젝트에 그 파일이 없습니다", path);
    PyMod *m = jb_calloc(sizeof(PyMod));
    m->path = jb_strdup(path);
    scanDefs(m, src);
    m->lib.id = jb_in(id);
    m->lib.cmds = m->cmds;
    m->lib.ncmds = m->n;
    MODS = jb_realloc(MODS, sizeof(PyMod *) * (NMODS + 1));
    MODS[NMODS++] = m;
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
    "    if type(e).__name__ == '_JawSend': return 'esendJaw 는 jaw.setup · sendto 로 실행한 파이썬 파일의 흐름 안에서만 "
    "씁니다 (JB 가 부른 파이썬 함수 안에서는 못 씀)'\n"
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
    "_jh.setUpJaw = _setUpJaw; _jh.sendJaw = _sendJaw; _jh.jawWait = _jawWait; _jh.jawVar = _jawVar; "
    "_jh.jawHouse = _jawHouse; _jh.jaw = _Jaw('')\n"
    "_jh.transmittToOther = _transmittToOther; _jh.isTransmitted = _isTransmitted; "
    "_jh.transmittContent = _transmittContent; _jh.transmittType = _transmittType\n"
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
