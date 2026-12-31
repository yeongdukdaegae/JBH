/* 운영체제 알림 — jaw.setAlert("글자"); 지금 · jaw.setAlert("글자") for ms; 그 시간 뒤 · jaw.clearAlert(); 예약 모두 없앰
 *   Windows 10+ : WinRT 토스트 (combase.dll 을 실행 중에 불러 씀) · 예약은 Windows 가 맡아 앱을 꺼도 울림
 *                 앱 이름 = HKCU\Software\Classes\AppUserModelId\<AUMID> 의 DisplayName (바로 가기 없이도 토스트가 뜸)
 *   리눅스 · 맥  : 따로 떨어진 sh 가 기다렸다 notify-send (없으면 gdbus) · osascript — 앱을 꺼도 울림 (로그아웃 ·
 *     재부팅하면 사라짐)
 *                 표 = ~/.cache/jdh-alerts/<앱>/<번호> (울리기 직전에 지움 · clearAlert 가 먼저 지우면 울리지 않음)
 *   wasm        : wasm/jbw/ 의 alert — APK 는 실행기 (Java) 의 JBAlert (AlarmManager · 앱을 꺼도) · 브라우저는
 *     Notification (열려 있는 동안만) */
#include "rt.h"
#ifdef _WIN32
#include <windows.h>
#undef S_OK /* winerror.h 의 S_OK 가 실행 신호 (rt.h) 를 가리지 않게 */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef JB_WASM
__attribute__((import_module("jbw"), import_name("alert"))) int jbw_alert(const char *s, double ms);
__attribute__((import_module("jbw"), import_name("alert_clear"))) void jbw_alert_clear(void);

int jb_alert(const char *s, double ms) { return jbw_alert(s, ms); }

void jb_alert_clear(void) { jbw_alert_clear(); }
#else
static const char *alName(void) { return P.name && *P.name ? P.name : "JawBreaker"; }

static unsigned long long alHash(const char *s) {
    unsigned long long h = 1469598103934665603ULL;
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211ULL;
    return h;
}
#ifdef _WIN32
typedef void *HS; /* HSTRING */

typedef struct {
    void **v;
} Wo; /* WinRT 개체 — 함수표만 (0 QueryInterface · 2 Release · 6 부터 그 인터페이스의 함수) */

static struct {
    int st;
    HRESULT(WINAPI *init)(int);
    HRESULT(WINAPI *fac)(HS, const GUID *, void **);
    HRESULT(WINAPI *act)(HS, void **);
    HRESULT(WINAPI *mk)(const wchar_t *, UINT32, HS *);
    HRESULT(WINAPI *del)(HS);
} RO;

static const GUID ID_MGR = {0x50ac103f, 0xd235, 0x4598, {0xbb, 0xef, 0x98, 0xfe, 0x4d, 0x1a, 0x3a, 0xd4}},
                  ID_TOAST = {0x04124b20, 0x82c6, 0x4229, {0xb1, 0x09, 0xfd, 0x9e, 0xd4, 0x66, 0x2b, 0x53}},
                  ID_SCHED = {0xe7bed191, 0x0bb9, 0x4189, {0x83, 0x94, 0x31, 0x76, 0x1b, 0x47, 0x6f, 0xd7}},
                  ID_XML = {0xf7f3a506, 0x1e87, 0x42d6, {0xbc, 0xfb, 0xb8, 0xc8, 0x09, 0xfa, 0x54, 0x94}},
                  ID_XMLIO = {0x6cd0e74e, 0xee65, 0x4489, {0x9e, 0xbf, 0xca, 0x43, 0xe8, 0x7b, 0xa6, 0x37}};
#define WF(o, k, ...) ((HRESULT(WINAPI *)(void *, ##__VA_ARGS__))((o)->v[k]))

static void woFree(Wo *o) {
    if (o) ((ULONG(WINAPI *)(void *))o->v[2])(o);
}

static int roLoad(void) {
    if (!RO.st) {
        HMODULE h = LoadLibraryW(L"combase.dll");
        RO.st = -1;
        if (h) {
            *(FARPROC *)&RO.init = GetProcAddress(h, "RoInitialize");
            *(FARPROC *)&RO.fac = GetProcAddress(h, "RoGetActivationFactory");
            *(FARPROC *)&RO.act = GetProcAddress(h, "RoActivateInstance");
            *(FARPROC *)&RO.mk = GetProcAddress(h, "WindowsCreateString");
            *(FARPROC *)&RO.del = GetProcAddress(h, "WindowsDeleteString");
            if (RO.init && RO.fac && RO.act && RO.mk && RO.del) RO.st = 1;
        }
    }
    if (RO.st == 1) RO.init(1); /* 이 스레드 · 이미 다른 꼴로 켜져 있어도 됨 */
    return RO.st == 1;
}

static HS hsOf(const wchar_t *w) {
    HS h = NULL;
    RO.mk(w, (UINT32)wcslen(w), &h);
    return h;
}

static Wo *roFac(const wchar_t *cls, const GUID *id) {
    HS h = hsOf(cls);
    Wo *o = NULL;
    if (RO.fac(h, id, (void **)&o) < 0) o = NULL;
    RO.del(h);
    return o;
}

static wchar_t *alW(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = calloc((size_t)(n > 0 ? n : 1), sizeof *w);
    if (w && n > 0) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

static Wo *alNotifier(void) { /* 이 앱의 토스트 보내는 것 (IToastNotifier) */
    wchar_t aid[64], key[160];
    _snwprintf(aid, 64, L"JawBreaker.App.%016llx", alHash(alName()));
    aid[63] = 0;
    _snwprintf(key, 160, L"Software\\Classes\\AppUserModelId\\%ls", aid);
    key[159] = 0;
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) == ERROR_SUCCESS) {
        wchar_t *nm = alW(alName());
        if (nm) {
            RegSetValueExW(k, L"DisplayName", 0, REG_SZ, (const BYTE *)nm, (DWORD)((wcslen(nm) + 1) * sizeof *nm));
            free(nm);
        }
        RegCloseKey(k);
    }
    Wo *m = roFac(L"Windows.UI.Notifications.ToastNotificationManager", &ID_MGR), *n = NULL;
    if (!m) return NULL;
    HS h = hsOf(aid);
    if (WF(m, 7, HS, Wo **)(m, h, &n) < 0) n = NULL;
    RO.del(h);
    woFree(m);
    return n;
}

static void xmlPut(char *o, size_t *k, const char *s) {
    for (; *s; s++) {
        const char *r = *s == '&' ? "&amp;" : *s == '<' ? "&lt;" : *s == '>' ? "&gt;" : NULL;
        if (r) {
            while (*r) o[(*k)++] = *r++;
        } else if ((unsigned char)*s >= 32 || *s == '\n') o[(*k)++] = *s;
    }
}

int jb_alert(const char *s, double ms) {
    if (!roLoad()) return 0;
    Wo *nt = alNotifier();
    if (!nt) return 0;
    int ok = 0;
    char *x = malloc((strlen(s) + strlen(alName())) * 5 + 256);
    size_t k = 0;
    const char *a = "<toast><visual><binding template=\"ToastGeneric\"><text>", *b = "</text><text>",
               *z = "</text></binding></visual></toast>";
    memcpy(x, a, strlen(a));
    k = strlen(a);
    xmlPut(x, &k, alName());
    memcpy(x + k, b, strlen(b));
    k += strlen(b);
    xmlPut(x, &k, s);
    memcpy(x + k, z, strlen(z) + 1);
    wchar_t *xw = alW(x);
    free(x);
    HS cls = hsOf(L"Windows.Data.Xml.Dom.XmlDocument"), hx = hsOf(xw);
    free(xw);
    Wo *d = NULL, *io = NULL, *doc = NULL, *f = NULL, *t = NULL;
    if (RO.act(cls, (void **)&d) >= 0 && WF(d, 0, const GUID *, Wo **)(d, &ID_XMLIO, &io) >= 0 &&
        WF(io, 6, HS)(io, hx) >= 0 && WF(d, 0, const GUID *, Wo **)(d, &ID_XML, &doc) >= 0) {
        if (ms <= 0) {
            f = roFac(L"Windows.UI.Notifications.ToastNotification", &ID_TOAST);
            if (f && WF(f, 6, Wo *, Wo **)(f, doc, &t) >= 0) ok = WF(nt, 6, Wo *)(nt, t) >= 0;
        } else {
            /* 이미 지난 때는 받지 않으므로 적어도 1초 뒤 */
            FILETIME ft;
            GetSystemTimeAsFileTime(&ft);
            INT64 at = (INT64)(((UINT64)ft.dwHighDateTime << 32) | ft.dwLowDateTime) +
                       (INT64)((ms < 1000 ? 1000 : ms) * 10000);
            f = roFac(L"Windows.UI.Notifications.ScheduledToastNotification", &ID_SCHED);
            if (f && WF(f, 6, Wo *, INT64, Wo **)(f, doc, at, &t) >= 0) ok = WF(nt, 9, Wo *)(nt, t) >= 0;
        }
    }
    woFree(t);
    woFree(f);
    woFree(doc);
    woFree(io);
    woFree(d);
    woFree(nt);
    RO.del(cls);
    RO.del(hx);
    return ok;
}

void jb_alert_clear(void) {
    if (!roLoad()) return;
    Wo *nt = alNotifier(), *l = NULL;
    if (!nt) return;
    if (WF(nt, 11, Wo **)(nt, &l) >= 0 && l) { /* IVectorView: 6 GetAt · 7 Size */
        UINT32 n = 0;
        WF(l, 7, UINT32 *)(l, &n);
        if (getenv("JDH_ALERTLOG")) printf("[alert] scheduled %u\n", (unsigned)n);
        for (UINT32 i = 0; i < n; i++) {
            Wo *t = NULL;
            if (WF(l, 6, UINT32, Wo **)(l, i, &t) >= 0 && t) {
                WF(nt, 10, Wo *)(nt, t);
                woFree(t);
            }
        }
        woFree(l);
    }
    woFree(nt);
}
#else
#include <dirent.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;

static int alDir(char *o, size_t n) {
    const char *c = getenv("XDG_CACHE_HOME"), *h = getenv("HOME");
    char b[3000];
    if (c && *c) snprintf(b, sizeof b, "%s", c);
    else if (h && *h) snprintf(b, sizeof b, "%s/.cache", h);
    else return 0;
    mkdir(b, 0700);
    strncat(b, "/jdh-alerts", sizeof b - strlen(b) - 1);
    mkdir(b, 0700);
    snprintf(o, n, "%s/%016llx", b, alHash(alName()));
    mkdir(o, 0700);
    return 1;
}

int jb_alert(const char *s, double ms) {
    static unsigned seq;
    char dir[3200] = "", tok[3400] = "", sec[40];
    snprintf(sec, sizeof sec, "%.3f", ms > 0 ? ms / 1000 : 0.0);
    if (ms > 0) {
        if (!alDir(dir, sizeof dir)) return 0;
        snprintf(tok, sizeof tok, "%s/%ld-%d-%u", dir, (long)time(NULL), (int)getpid(), seq++);
        FILE *f = fopen(tok, "w");
        if (!f) return 0;
        fclose(f);
    }
    /* $1 초 · $2 표 · $3 앱 이름 · $4 글자 — 글자는 인자로만 넘김 (명령으로 읽히지 않음) */
    static const char *sh =
        "trap '' HUP; "
#ifdef __APPLE__
        "[ -x /usr/bin/osascript ] || exit 3; ( if [ -n \"$2\" ]; then sleep \"$1\"; rm \"$2\" || exit 0; fi; "
        "/usr/bin/osascript -e 'on run a' -e 'display notification (item 2 of a) "
        "with title (item 1 of a)' -e 'end run' \"$3\" \"$4\" ) </dev/null >/dev/null 2>&1 &";
#else
        "command -v notify-send >/dev/null 2>&1 || command -v gdbus >/dev/null 2>&1 || exit 3; "
        "( if [ -n \"$2\" ]; then sleep \"$1\"; rm \"$2\" || exit 0; fi; "
        "if command -v notify-send >/dev/null 2>&1; then notify-send -a \"$3\" -- \"$3\" \"$4\"; "
        "else gdbus call --session --dest org.freedesktop.Notifications --object-path "
        "/org/freedesktop/Notifications --method org.freedesktop.Notifications.Notify \"$3\" 0 '' \"$3\" \"$4\" "
        "'[]' '{}' -- -1; fi ) </dev/null >/dev/null 2>&1 &";
#endif
    char *av[] = {"sh", "-c", (char *)sh, "jb-alert", sec, tok, (char *)alName(), (char *)s, NULL};
    pid_t p;
    int st = 0;
    posix_spawnattr_t at;
    posix_spawnattr_init(&at);
    /* 터미널의 Ctrl+C 에 같이 끝나지 않게 */
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
    posix_spawnattr_setpgroup(&at, 0);
    int e = posix_spawn(&p, "/bin/sh", NULL, &at, av, environ);
    posix_spawnattr_destroy(&at);
    if (e || waitpid(p, &st, 0) < 0 || !WIFEXITED(st) || WEXITSTATUS(st)) {
        if (*tok) unlink(tok);
        return 0;
    }
    return 1;
}

void jb_alert_clear(void) {
    char dir[3200];
    if (!alDir(dir, sizeof dir)) return;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    char p[3600];
    while ((e = readdir(d)))
        if (e->d_name[0] != '.') {
            snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
            unlink(p);
        }
    closedir(d);
}
#endif
#endif
