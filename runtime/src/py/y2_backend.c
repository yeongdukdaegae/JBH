/* y2_backend.c — 파이썬 찾기 · 풀기 · 켜기
 * py.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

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
static void (*pInit)(int);
static void *(*pSave)(void);
static int (*pEnsure)(void);
static void (*pRelease)(int);
static PyO (*pAddMod)(const char *);
static PyO (*pModDict)(PyO);
static PyO (*pRun)(const char *, int, PyO, PyO, void *);
static PyO (*pGet)(PyO, const char *);
static PyO (*pCallO)(PyO, PyO);
static PyO (*pTupNew)(ptrdiff_t);
static int (*pTupSet)(PyO, ptrdiff_t, PyO);
static PyO (*pStr)(const char *, ptrdiff_t);
static const char *(*pUtf8)(PyO, ptrdiff_t *); /* Py_ssize_t = 포인터 크기 (Windows 의 long 은 32비트) */
static void (*pDec)(PyO);
static void (*pErrPrint)(void);
static PyO (*pTupGet)(PyO, ptrdiff_t);
static PyO (*pBytes)(const char *, ptrdiff_t);
static int (*pDictSet)(PyO, const char *, PyO);

typedef struct {
    const char *name;
    void *meth;
    int flags;
    const char *doc;
} PyMDef;

static PyO (*pCFunc)(PyMDef *, PyO, PyO);
static void (*pRestore)(void *);
static PyO FN; /* 도우미 _jb(op, a, b, c) */

static char *pyOp(const char *op, const char *a, const char *b, const char *c) { /* → malloc 한 꼬리표 글자 */
    const char *v[4] = {op, a ? a : "", b ? b : "", c ? c : ""};
    fflush(stdout);
    fflush(stderr);
    int g = pEnsure();
    PyO t = pTupNew(4);
    for (int i = 0; i < 4; i++) pTupSet(t, i, pStr(v[i], (ptrdiff_t)strlen(v[i])));
    PyO r = pCallO(FN, t);
    pDec(t);
    char *out;
    if (!r) {
        pErrPrint();
        out = jb_strdup("e파이썬 도우미가 멈췄습니다");
    } else {
        ptrdiff_t n = 0;
        const char *s = pUtf8(r, &n);
        if (!s) {
            pErrPrint();
            out = jb_strdup("e돌려준 값을 읽지 못했습니다");
        } else {
            out = jb_alloc(n + 1);
            memcpy(out, s, n);
            out[n] = 0;
        }
        pDec(r);
    }
    pRelease(g);
    return out;
}

static char *HOME;
#ifndef _WIN32
#include <sys/stat.h>

static int fileSize(const char *p, long long *sz) {
    struct stat st;
    if (stat(p, &st) || !S_ISREG(st.st_mode)) return 0;
    if (sz) *sz = st.st_size;
    return 1;
}

static void mkdirs(const char *p) {
    char *d = jb_strdup(p);
    for (char *q = d + 1; *q; q++)
        if (*q == '/') {
            *q = 0;
            mkdir(d, 0755);
            *q = '/';
        }
    mkdir(d, 0755);
    free(d);
}

static FILE *fopenU(const char *p, const char *m) { return fopen(p, m); }
#else
static wchar_t *W(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = jb_alloc(sizeof(wchar_t) * (n + 1));
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

static int fileSize(const char *p, long long *sz) {
    wchar_t *w = W(p);
    WIN32_FILE_ATTRIBUTE_DATA a;
    int ok = GetFileAttributesExW(w, GetFileExInfoStandard, &a);
    free(w);
    if (ok && sz) *sz = ((long long)a.nFileSizeHigh << 32) | a.nFileSizeLow;
    return ok && !(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
}

static void mkdirs(const char *p) {
    char *d = jb_strdup(p);
    for (char *q = d + 1; *q; q++)
        if (*q == '/' || *q == '\\') {
            char c = *q;
            *q = 0;
            wchar_t *w = W(d);
            CreateDirectoryW(w, NULL);
            free(w);
            *q = c;
        }
    wchar_t *w = W(d);
    CreateDirectoryW(w, NULL);
    free(w);
    free(d);
}

static FILE *fopenU(const char *p, const char *m) {
    wchar_t *w = W(p), *wm = W(m);
    FILE *f = _wfopen(w, wm);
    free(w);
    free(wm);
    return f;
}
#endif
static int sameFile(const char *p, const unsigned char *b, size_t n) {
    long long sz = -1;
    if (!fileSize(p, &sz) || sz != (long long)n) return 0;
    FILE *f = fopenU(p, "rb");
    if (!f) return 0;
    static char t[65536];
    size_t at = 0, r;
    while ((r = fread(t, 1, sizeof t, f)) > 0) {
        if (at + r > n || memcmp(b + at, t, r)) break;
        at += r;
    }
    fclose(f);
    return at == n && !r;
}

/* 프로젝트 파일 중 pre 로 시작하는 것 → dst/ (내용이 다른 것만 다시 씀 — 풀어 둔 것을 누가 고쳤으면 되돌아감) ·
 * 하나라도 있으면 1 */
static int unpackTo(const char *pre, const char *dst) {
    int any = 0;
    size_t pl = strlen(pre);
    for (int i = 0; i < P.nfiles; i++) {
        const char *p = P.files[i].path;
        if (strncmp(p, pre, pl)) continue;
        if (!any) {
            mkdirs(dst);
            any = 1;
        }
        char *f = jb_fmt("%s/%s", dst, p + pl);
        size_t n = 0;
        const unsigned char *b = proj_bytes(p, &n);
        if (b && !sameFile(f, b, n)) {
            char *dir = jb_strdup(f);
            char *sl = strrchr(dir, '/');
            if (sl) {
                *sl = 0;
                mkdirs(dir);
            }
            free(dir);
#ifndef _WIN32
            remove(f); /* 새 파일로 (불러온 적 있는 .dylib 를 제자리에서 고치면 맥의 서명 확인에 걸림) */
#endif
            FILE *o = b ? fopenU(f, "wb") : NULL;
            if (o) {
                fwrite(b, 1, n, o);
                fclose(o);
            }
        }
        free(f);
    }
    return any;
}

/* EXE 안에 묶인 파이썬 ("__python/…") → <EXE 이름>_data/python/ */
static char *unpackBundled(void) {
    char *dst = jb_fmt("%s/python", P.root);
    if (unpackTo("__python/", dst)) {
        /* 풀었으니 메모리에서 뺌 (수십 MB) */
        for (int i = 0; i < P.nfiles; i++)
            if (!strncmp(P.files[i].path, "__python/", 9)) {
                free(P.files[i].text);
                P.files[i].text = jb_strdup("");
                P.files[i].len = 0;
            }
        return dst;
    }
    free(dst);
    return NULL;
}

/* lib/site/ (pip install --target lib/site) → <EXE 이름>_data/site/ = sys.path */
static char *siteDir(void) {
    char *own = jb_fmt("%s/lib/site", P.root);
    long long z; /* 폴더째 돌릴 때 (묶음 없이) = 그 폴더 그대로 */
    {
        char *probe = NULL;
        for (int i = 0; i < P.nfiles && !probe; i++)
            if (!strncmp(P.files[i].path, "lib/site/", 9)) probe = jb_fmt("%s/%s", P.root, P.files[i].path);
        if (probe) {
            int on = fileSize(probe, &z);
            free(probe);
            if (on) return own;
        }
    }
    free(own);
    char *dst = jb_fmt("%s/site", P.root);
    if (unpackTo("lib/site/", dst)) return dst;
    free(dst);
    return NULL;
}

/* JawHelper 의 엔진 쪽 */
static void gil_unlock_ms(double ms) { jdh_jaw_wait(ms); }

static PyO pyTag(char k, const char *v) {
    char *t = jb_fmt("%c%s", k, v);
    PyO o = pStr(t, (ptrdiff_t)strlen(t));
    free(t);
    return o;
}

/* sendJaw 의 대상 (run.c 의 flowPath 와 같은 검사) — 넘어가기는 파이썬 예외로 */
static const char *flowPathPy(const char *raw) {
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
            jb_fail("", 0, "sendJaw: .jb · .py · .c · .cpp 파일만 실행할 수 있습니다 (%s)", p);
    }
    if (rt_foreign_kind(p) ? !foreign_seen(p) : !task_by_path(p))
        jb_fail(
            "", 0,
            "sendJaw(\"%s\"): 검사 때 찾지 못한 파일입니다 — 경로를 따옴표 안의 글자 상수로 적어야 실행 전에 검사됩니다",
            p);
    return p;
}

/* jb 모듈이 부르는 엔진 쪽: _host("read", 경로) → bytes ("" = 없음) · _host("call", "이름\0[JSON]") → "j…" / "e…" */
extern char *jdh__call_safe(const char *fn, const char *args);
static PyO hostOps(const char *op, const char *a, ptrdiff_t an);
#ifndef JB_WASM
extern __thread jmp_buf *JB_CATCH;
extern __thread char JB_CATCH_MSG[1024];
extern void jdh__save(void);
extern void jdh__restore(void);
#endif
static PyO hostFn(
    PyO self,
    PyO args) { /* JawHelper 의 엔진 쪽 — 엔진 오류는 "e…" (파이썬 쪽 _hr 이 RuntimeError 로 · 잡지 않으면 그 줄과 함께 게임 오류) */
    (void)self;
    ptrdiff_t on = 0, an = 0;
    const char *op = pUtf8(pTupGet(args, 0), &on), *a = pUtf8(pTupGet(args, 1), &an);
    if (!op || !a) return pStr("", 0);
    if (!strcmp(op, "wait")) return hostOps(op, a, an); /* 파이썬 잠금을 놓은 채라 가로채지 않음 */
#ifdef JB_WASM
    return hostOps(op, a, an); /* wasm = 엔진 오류는 JS 예외 (wasm.c) */
#else
    jmp_buf jb;
    jmp_buf *prev = JB_CATCH;
    JB_CATCH = &jb;
    jdh__save();
    if (setjmp(jb)) {
        JB_CATCH = prev;
        jdh__restore();
        return pyTag('e', JB_CATCH_MSG);
    }
    PyO r = hostOps(op, a, an);
    JB_CATCH = prev;
    return r;
#endif
}

static PyO hostOps(const char *op, const char *a, ptrdiff_t an) {
    /* JawHelper — 틀리면 jb_fail (파이썬 오류가 아니라 게임 오류) */
    if (!strcmp(op, "setup")) {
        jdh_jaw_setup(a);
        return pStr("n", 1);
    }
    if (!strcmp(op, "send")) {
        const char *p = flowPathPy(a);
        return pyTag('s', p);
    }
    /* 전송 */
    if (!strcmp(op, "tmsend")) {
        const char *m = a + strlen(a) + 1;
        if (m > a + an) m = "";
        const char *t = m + strlen(m) + 1;
        if (t > a + an) t = "";
        jdh_jaw_transmit(a, m, t);
        return pStr("n", 1);
    }
    if (!strcmp(op, "tmed")) return pStr(jdh_jaw_tmed(a) ? "1" : "0", 1);
    if (!strcmp(op, "tmty")) {
        const char *r = jdh_jaw_tmty(a);
        return pStr(r, (ptrdiff_t)strlen(r));
    }
    if (!strcmp(op, "tmcn")) {
        const char *w = a + strlen(a) + 1;
        if (w > a + an) w = "";
        const char *r = jdh_jaw_tmcn(a, w);
        return pyTag('n', r);
    }
    /* 파이썬 잠금을 먼저 놓고 (다른 흐름 · JB 가 파이썬을 부를 수 있게) */
    if (!strcmp(op, "wait")) {
        void *ts = pSave();
        gil_unlock_ms(strtod(a, NULL));
        pRestore(ts);
        return pStr("n", 1);
    }
    if (!strcmp(op, "var")) {
        extern int house_find(const char *, int *, int *, int *, void **);
        int ty, r, c;
        void *p;
        jdh_jaw_var(a, 0, 0, 0);
        house_find(a, &ty, &r, &c, &p);
        char b[96];
        snprintf(b, sizeof b, "n%d,%d,%d,%.0f",
                 ty == TY_INT     ? 1
                 : ty == TY_FLOAT ? 2
                 : ty == TY_BIT   ? 3
                                  : 4,
                 r, c, (double)(uintptr_t)p);
        return pStr(b, (ptrdiff_t)strlen(b));
    }
    if (!strcmp(op, "use")) {
        extern void jdh_jaw_use(const char *, const char *);
        const char *al = a + strlen(a) + 1;
        if (al > a + an) al = "";
        jdh_jaw_use(a, al);
        return pStr("n", 1);
    }
    if (!strcmp(op, "cmd")) {
        extern char *jdh__jawcall_safe(const char *, const char *);
        const char *js = a + strlen(a) + 1;
        if (js > a + an) js = "[]";
        char *r = jdh__jawcall_safe(a, js);
        PyO o = pStr(r, (ptrdiff_t)strlen(r));
        free(r);
        return o;
    }
    if (!strcmp(op, "house")) {
        int n = 0;
        void *p = jdh_jaw_house(atoi(a), &n);
        char b[64];
        snprintf(b, sizeof b, "n%.0f,%d", (double)(uintptr_t)p, n);
        return pStr(b, (ptrdiff_t)strlen(b));
    }
    if (!strcmp(op, "read")) {
        size_t n = 0;
        const unsigned char *b = proj_bytes(a, &n);
        return b ? pBytes((const char *)b, (ptrdiff_t)n) : pStr("", 0);
    }
    const char *js = a + strlen(a) + 1;
    if (js > a + an) js = "[]";
    char *r = jdh__call_safe(a, js);
    PyO o = pStr(r, (ptrdiff_t)strlen(r));
    free(r);
    return o;
}

static PyMDef HOSTDEF = {"_host", (void *)hostFn, 1 /* METH_VARARGS */, NULL};

static void *openLib(char **why) {
    const char *h = getenv("JDH_PYHOME");
    if (h && *h) HOME = jb_strdup(h);
    else HOME = unpackBundled();
#ifdef _WIN32
    if (!HOME) { /* 실행 파일 옆 python/ */
        wchar_t me[MAX_PATH];
        GetModuleFileNameW(NULL, me, MAX_PATH);
        wchar_t *s = wcsrchr(me, L'\\');
        if (s) *s = 0;
        char u[MAX_PATH * 3];
        WideCharToMultiByte(CP_UTF8, 0, me, -1, u, sizeof u, NULL, NULL);
        HOME = jb_fmt("%s/python", u);
    }
    for (char *q = HOME; *q; q++)
        if (*q == '/') *q = '\\';
    char *pat = jb_fmt("%s\\python3*.dll", HOME);
    wchar_t *wp = W(pat);
    WIN32_FIND_DATAW fd;
    HANDLE fh = FindFirstFileW(wp, &fd);
    free(wp);
    free(pat);
    wchar_t best[MAX_PATH] = L"";
    if (fh != INVALID_HANDLE_VALUE) {
        do {
            if (wcslen(fd.cFileName) > wcslen(L"python3.dll") && wcslen(fd.cFileName) > wcslen(best))
                wcscpy(best, fd.cFileName);
        } while (FindNextFileW(fh, &fd));
        FindClose(fh);
    }
    if (!*best) {
        *why = jb_fmt("파이썬을 찾지 못했습니다 (%s 에 python3XX.dll 이 없습니다)", HOME);
        return NULL;
    }
    /* DLL 을 불러오기 전에 (파이썬의 C 런타임이 처음 읽는 환경) */
    {
        char *e = jb_fmt("PYTHONHOME=%s", HOME);
        _putenv(e);
        free(e);
    }
    _putenv("PYTHONUTF8=1");
    _putenv("PYTHONIOENCODING=utf-8");
    _putenv("PYTHONDONTWRITEBYTECODE=1");
    wchar_t *wh = W(HOME);
    SetDllDirectoryW(wh);
    wchar_t full[MAX_PATH * 2];
    swprintf(full, MAX_PATH * 2, L"%ls\\%ls", wh, best);
    free(wh);
    HMODULE m = LoadLibraryExW(full, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!m) {
        *why = jb_fmt("파이썬 DLL 을 불러오지 못했습니다 (오류 %lu)", GetLastError());
        return NULL;
    }
    return m;
#else
    const char *lib = getenv("JDH_PYLIB");
    void *m = NULL;
    if (lib && *lib) m = dlopen(lib, RTLD_NOW | RTLD_GLOBAL);
    /* 같이 넣은 파이썬 (tools/pybundle.py): <HOME>/common = 표준 라이브러리 · <HOME>/<대상> = 이 OS · CPU 의 것 */
    if (HOME && !m) {
        char *so = jb_fmt("%s/" JB_PYTARGET "/lib/" JB_PYSO, HOME);
        if (fileSize(so, NULL)) {
            m = dlopen(so, RTLD_NOW | RTLD_GLOBAL);
            if (!m) {
                *why = jb_fmt("같이 넣은 파이썬을 불러오지 못했습니다 (%s)", dlerror());
                return NULL;
            }
            char *h2 = jb_fmt("%s/common:%s/" JB_PYTARGET, HOME, HOME);
            free(HOME);
            HOME = h2;
        }
        free(so);
    }
    static const char *names[] = {"libpython3.so",
                                  "libpython3.14.so.1.0",
                                  "libpython3.13.so.1.0",
                                  "libpython3.12.so.1.0",
                                  "libpython3.11.so.1.0",
                                  "libpython3.10.so.1.0",
                                  NULL};
    for (int i = 0; !m && names[i]; i++) m = dlopen(names[i], RTLD_NOW | RTLD_GLOBAL);
#ifdef __APPLE__
    /* macOS: python.org 설치본 (Python.framework) · Homebrew (Apple 실리콘 /opt/homebrew · 인텔 /usr/local) */
    for (int v = 14; !m && v >= 10; v--) {
        const char *pre[] = {"/Library/Frameworks/Python.framework/Versions/3.%d/Python",
                             "/opt/homebrew/opt/python@3.%d/Frameworks/Python.framework/Versions/3.%d/Python",
                             "/usr/local/opt/python@3.%d/Frameworks/Python.framework/Versions/3.%d/Python",
                             "/opt/homebrew/lib/libpython3.%d.dylib",
                             "/usr/local/lib/libpython3.%d.dylib",
                             NULL};
        for (int k = 0; !m && pre[k]; k++) {
            char *f = jb_fmt(pre[k], v, v);
            m = dlopen(f, RTLD_NOW | RTLD_GLOBAL);
            free(f);
        }
    }
#endif
    if (!m) {
        *why = jb_fmt("파이썬을 찾지 못했습니다 (libpython3 · JDH_PYLIB)");
        return NULL;
    }
    return m;
#endif
}
#ifndef _WIN32
/* jawbreaker --python <인자…>: 같이 넣은 파이썬을 보통의 python 처럼 (jdh run 이 파이썬 서버를 돌릴 때 · JDH_PYHOME =
 * sdk/python-unix) */
int py_main(int argc, char **argv) {
    char *why = NULL;
    void *m = openLib(&why);
    int (*bm)(int, char **) = m ? (int (*)(int, char **))DLSYM(m, "Py_BytesMain") : NULL;
    if (!bm) {
        fprintf(stderr, "%s\n", why ? why : "파이썬을 불러오지 못했습니다");
        return 96;
    }
    if (HOME) {
        setenv("PYTHONHOME", HOME, 1);
        setenv("PYTHONNOUSERSITE", "1", 1);
        unsetenv("PYTHONPATH");
    }
    return bm(argc, argv);
}
#endif
static void pyFail(const char *t) { jb_fail("", 0, "Python: %s", t); }

static int backendBoot(char **why) {
    void *m = openLib(why);
    if (!m) return 0;
#define S(v, n) \
    do { \
        *(void **)&v = DLSYM(m, n); \
        if (!v) pyFail("파이썬 함수 " n " 이(가) 없습니다 (3.8 이상이 필요합니다)"); \
    } while (0)
    S(pInit, "Py_InitializeEx");
    S(pSave, "PyEval_SaveThread");
    S(pEnsure, "PyGILState_Ensure");
    S(pRelease, "PyGILState_Release");
    S(pAddMod, "PyImport_AddModule");
    S(pModDict, "PyModule_GetDict");
    S(pRun, "PyRun_StringFlags");
    S(pGet, "PyDict_GetItemString");
    S(pCallO, "PyObject_CallObject");
    S(pTupNew, "PyTuple_New");
    S(pTupSet, "PyTuple_SetItem");
    S(pStr, "PyUnicode_FromStringAndSize");
    S(pUtf8, "PyUnicode_AsUTF8AndSize");
    S(pDec, "Py_DecRef");
    S(pErrPrint, "PyErr_Print");
    S(pTupGet, "PyTuple_GetItem");
    S(pBytes, "PyBytes_FromStringAndSize");
    S(pDictSet, "PyDict_SetItemString");
    S(pCFunc, "PyCFunction_NewEx");
    S(pRestore, "PyEval_RestoreThread");
#undef S
#ifndef _WIN32
    setenv("PYTHONUTF8", "1", 1);
    setenv("PYTHONIOENCODING", "utf-8", 1);
    setenv("PYTHONDONTWRITEBYTECODE", "1", 1);
#endif
#ifndef _WIN32
    char *oh = getenv("PYTHONHOME"), *op = getenv("PYTHONPATH"), *on = getenv("PYTHONNOUSERSITE");
    oh = oh ? jb_strdup(oh) : NULL;
    op = op ? jb_strdup(op) : NULL;
    /* 그 PC 사용자의 꾸러미 (~/.local) 가 섞이지 않게 */
    if (HOME) {
        setenv("PYTHONHOME", HOME, 1);
        unsetenv("PYTHONPATH");
        setenv("PYTHONNOUSERSITE", "1", 1);
    }
    pInit(0);
    /* 게임이 띄우는 다른 프로그램 (zer.spawn · subprocess 의 python3 등) 은 제 파이썬을 쓰게 되돌림 (os.environ 도)
     * */
    if (HOME) {
        PyO d0 = pModDict(pAddMod("__main__")),
            r0 = pRun(on ? "import os\nos.environ.pop('PYTHONHOME', None)\n"
                         : "import os\nos.environ.pop('PYTHONHOME', None)\nos.environ.pop('PYTHONNOUSERSITE', None)\n",
                      257, d0, d0, NULL);
        if (r0) pDec(r0);
        else pErrPrint();
        if (oh) setenv("PYTHONHOME", oh, 1);
        else unsetenv("PYTHONHOME");
        if (op) setenv("PYTHONPATH", op, 1);
        if (!on) unsetenv("PYTHONNOUSERSITE");
    }
    free(oh);
    free(op);
#else
    pInit(0);
#endif
    PyO d = pModDict(pAddMod("__main__"));
    PyO r = pRun(HELPER, 257 /* Py_file_input */, d, d, NULL);
    if (!r) {
        pErrPrint();
        pyFail("도우미 코드를 돌리지 못했습니다 (표준 라이브러리가 없을 수 있습니다)");
    }
    pDec(r);
    FN = pGet(d, "_jb"); /* 빌린 참조 — __main__ 이 살아 있는 동안 */
    {
        PyO h = pCFunc(&HOSTDEF, NULL, NULL);
        if (h) {
            pDictSet(d, "_host", h);
            pDec(h);
        }
    }
    pSave(); /* 파이썬 GIL 을 놓음 (부를 때마다 PyGILState_Ensure) */
    return 1;
}
