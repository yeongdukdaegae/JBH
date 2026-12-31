/* 파일 고르기 창 (Windows · 리눅스) (jaw.exportFile = 저장 창 · jaw.openFile = 열기 창) — 편집기의 내려받기 · 파일
 *   고르기와 같은 역할
   windows.h 의 S_OK 등이 실행기의 이름과 겹쳐서 따로 둔 파일 */
const char *jb_pick_exts; /* 열기 · 저장 창의 종류 (jaw.openExFile · saveExFile · "png|jpg" · NULL = 기본) */
#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <wchar.h>
#include <string.h>

int jb_win_pick(int save, const char *defName, char *out, size_t outn) {
    wchar_t buf[4096] = L"";
    if (defName && *defName) MultiByteToWideChar(CP_UTF8, 0, defName, -1, buf, 4096);
    OPENFILENAMEW o;
    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o;
    o.hwndOwner = GetActiveWindow();
    o.lpstrFile = buf;
    o.nMaxFile = 4096;
    o.lpstrFilter = L"Jawbreaker (*.jbx;*.json)\0*.jbx;*.json\0*.*\0*.*\0\0";
    wchar_t flt[600];
    wchar_t dext[32] = L"";
    if (jb_pick_exts && *jb_pick_exts) { /* jaw.openExFile / saveExFile("png|jpg") — 그 종류 먼저 · 모든 파일 */
        wchar_t pat[260];
        int k = 0;
        const char *q = jb_pick_exts;
        while (*q && k < 240) {
            while (*q == '|' || *q == ' ' || *q == '*' || *q == '.') q++;
            if (!*q) break;
            if (k) pat[k++] = L';';
            pat[k++] = L'*';
            pat[k++] = L'.';
            while (*q && *q != '|' && *q != ' ' && k < 250) pat[k++] = (wchar_t)(unsigned char)*q++;
        }
        pat[k] = 0;
        if (k > 2) {
            int d = 0;
            for (int j = 2; j < k && pat[j] != L';' && d < 30; j++) dext[d++] = pat[j];
            dext[d] = 0;
        }
        int n = _snwprintf(flt, 560, L"%ls%lc%ls%lc*.*%lc*.*%lc", pat, 0, pat, 0, 0, 0);
        if (n > 0) {
            flt[n] = 0;
            o.lpstrFilter = flt;
        }
    }
    o.lpstrDefExt = save ? (dext[0] ? dext : L"jbx") : NULL;
    o.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST));
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    BOOL ok = save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o);
    if (!ok) return 0;
    return WideCharToMultiByte(CP_UTF8, 0, buf, -1, out, (int)outn, NULL, NULL) > 0;
}

/* Windows 표시 언어 → "ko" · "en" · "ja" · "zh-CN" · "zh-TW" (jdh.h 의 jdh_lang · JDH_LANG 이 없을 때) */
/* jaw.Lang: 시스템 표시 언어의 태그 그대로 (ko-KR · fr-FR …) */
void jb_sys_lang(char *out, int n) {
    wchar_t w[86] = L"";
    out[0] = 0;
    if (LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), w, 85, 0) > 0)
        WideCharToMultiByte(CP_UTF8, 0, w, -1, out, n, NULL, NULL);
}

const char *jb_win_ui_lang(void) {
    LANGID id = GetUserDefaultUILanguage();
    WORD pri = PRIMARYLANGID(id), sub = SUBLANGID(id);
    return pri == LANG_KOREAN     ? "ko"
           : pri == LANG_JAPANESE ? "ja"
           : pri == LANG_CHINESE
               ? (sub == SUBLANG_CHINESE_SIMPLIFIED || sub == SUBLANG_CHINESE_SINGAPORE ? "zh-CN" : "zh-TW")
               : "en";
}
#elif !defined(JB_WASM)
/* 리눅스: 파일 고르기 창 — ① xdg-desktop-portal (D-Bus · 그 데스크톱의 창 · Flatpak 안에서도) → ② zenity → ③ kdialog
 *   libdbus 는 실행 중에 불러 씀 (dlopen · 없으면 건너뜀) · 셋 다 없으면 0 (부르는 쪽이 터미널 입력 · 지금 폴더로) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dlfcn.h>
#include <time.h>
#include <sys/wait.h>

/* libdbus-1 의 쓰는 부분만 (머리 파일 없이 · 구조체 DBusMessageIter 는 크기만 맞춤) */
typedef struct {
    void *d[14];
} DIter; /* DBusMessageIter = 포인터 3 + int 11 이하 — 넉넉히 */

typedef struct {
    const char *name, *message;
    unsigned dummy;
    void *padding;
} DErr;

static struct {
    int tried, ok;
    void *(*bus_get)(int, DErr *);
    void (*err_init)(DErr *);
    void (*err_free)(DErr *);
    const char *(*unique_name)(void *);
    void (*add_match)(void *, const char *, DErr *);
    void *(*new_call)(const char *, const char *, const char *, const char *);
    void (*iter_init_append)(void *, DIter *);
    int (*append_basic)(DIter *, int, const void *);
    int (*open_container)(DIter *, int, const char *, DIter *);
    int (*close_container)(DIter *, DIter *);
    void *(*send_block)(void *, void *, int, DErr *);
    void (*unref)(void *);
    void (*flush)(void *);
    int (*read_write)(void *, int);
    void *(*pop)(void *);
    int (*is_signal)(void *, const char *, const char *);
    const char *(*get_path)(void *);
    int (*iter_init)(void *, DIter *);
    int (*arg_type)(DIter *);
    void (*recurse)(DIter *, DIter *);
    int (*next)(DIter *);
    void (*get_basic)(DIter *, void *);
} DB;

static int dbLoad(void) {
    if (DB.tried) return DB.ok;
    DB.tried = 1;
    void *h = dlopen("libdbus-1.so.3", RTLD_NOW);
    if (!h) return 0;
    int miss = 0;
#define DBF(f, n) \
    do { \
        *(void **)&DB.f = dlsym(h, n); \
        if (!DB.f) miss = 1; \
    } while (0)
    DBF(bus_get, "dbus_bus_get");
    DBF(err_init, "dbus_error_init");
    DBF(err_free, "dbus_error_free");
    DBF(unique_name, "dbus_bus_get_unique_name");
    DBF(add_match, "dbus_bus_add_match");
    DBF(new_call, "dbus_message_new_method_call");
    DBF(iter_init_append, "dbus_message_iter_init_append");
    DBF(append_basic, "dbus_message_iter_append_basic");
    DBF(open_container, "dbus_message_iter_open_container");
    DBF(close_container, "dbus_message_iter_close_container");
    DBF(send_block, "dbus_connection_send_with_reply_and_block");
    DBF(unref, "dbus_message_unref");
    DBF(flush, "dbus_connection_flush");
    DBF(read_write, "dbus_connection_read_write");
    DBF(pop, "dbus_connection_pop_message");
    DBF(is_signal, "dbus_message_is_signal");
    DBF(get_path, "dbus_message_get_path");
    DBF(iter_init, "dbus_message_iter_init");
    DBF(arg_type, "dbus_message_iter_get_arg_type");
    DBF(recurse, "dbus_message_iter_recurse");
    DBF(next, "dbus_message_iter_next");
    DBF(get_basic, "dbus_message_iter_get_basic");
#undef DBF
    DB.ok = !miss;
    return DB.ok;
}

enum { T_STR = 's', T_BOOL = 'b', T_U32 = 'u', T_ARR = 'a', T_VAR = 'v', T_DICT = 'e', T_OBJ = 'o' };

static void dictStr(DIter *dict, const char *k, const char *v, int bool_) { /* a{sv} 에 한 칸 */
    DIter e, var;
    DB.open_container(dict, T_DICT, NULL, &e);
    DB.append_basic(&e, T_STR, &k);
    if (bool_) {
        int b = 1;
        DB.open_container(&e, T_VAR, "b", &var);
        DB.append_basic(&var, T_BOOL, &b);
    } else {
        DB.open_container(&e, T_VAR, "s", &var);
        DB.append_basic(&var, T_STR, &v);
    }
    DB.close_container(&e, &var);
    DB.close_container(dict, &e);
}

static int uriToPath(const char *u, char *out, size_t n) { /* file:///a%20b → /a b */
    if (strncmp(u, "file://", 7)) return 0;
    u += 7;
    size_t k = 0;
    for (; *u && k + 1 < n; u++) {
        if (*u == '%' && u[1] && u[2]) {
            char h[3] = {u[1], u[2], 0};
            out[k++] = (char)strtol(h, NULL, 16);
            u += 2;
        } else out[k++] = *u;
    }
    out[k] = 0;
    return k > 0;
}

static int portalPick(int save, const char *defName, char *out, size_t outn) {
    if (!getenv("DBUS_SESSION_BUS_ADDRESS") && !getenv("XDG_RUNTIME_DIR")) return -1;
    if (!dbLoad()) return -1;
    DErr er;
    DB.err_init(&er);
    void *c = DB.bus_get(0 /* DBUS_BUS_SESSION */, &er);
    if (!c) {
        DB.err_free(&er);
        return -1;
    }
    /* 응답이 올 길 (Request 개체) 을 미리 알아 두고 신호를 받게 — 부른 뒤에 받으면 놓칠 수 있음 */
    char tok[32], path[256], sender[128];
    snprintf(tok, sizeof tok, "jb%ld%d", (long)time(NULL), (int)getpid());
    snprintf(sender, sizeof sender, "%s", DB.unique_name(c) + 1);
    for (char *p = sender; *p; p++)
        if (*p == '.') *p = '_';
    snprintf(path, sizeof path, "/org/freedesktop/portal/desktop/request/%s/%s", sender, tok);
    char rule[512];
    snprintf(rule, sizeof rule, "type='signal',interface='org.freedesktop.portal.Request',member='Response',path='%s'",
             path);
    DB.add_match(c, rule, &er);
    if (er.name) {
        DB.err_free(&er);
        return -1;
    }
    void *m = DB.new_call("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                          "org.freedesktop.portal.FileChooser", save ? "SaveFile" : "OpenFile");
    DIter it, dict;
    DB.iter_init_append(m, &it);
    const char *parent = "", *title = save ? "저장" : "열기", *tp = tok;
    DB.append_basic(&it, T_STR, &parent);
    DB.append_basic(&it, T_STR, &title);
    DB.open_container(&it, T_ARR, "{sv}", &dict);
    dictStr(&dict, "handle_token", tp, 0);
    dictStr(&dict, "modal", NULL, 1);
    if (save && defName && *defName) dictStr(&dict, "current_name", defName, 0);
    DB.close_container(&it, &dict);
    void *rep = DB.send_block(c, m, 30000, &er);
    DB.unref(m);
    if (!rep) {
        DB.err_free(&er);
        return -1;
    } /* 포털이 없음 */
    DB.unref(rep);
    int got = -1;
    while (got < 0 && DB.read_write(c, -1)) { /* 사용자가 고르거나 취소할 때까지 */
        void *s;
        while ((s = DB.pop(c))) {
            if (DB.is_signal(s, "org.freedesktop.portal.Request", "Response") && DB.get_path(s) &&
                !strcmp(DB.get_path(s), path)) {
                DIter a;
                unsigned code = 2;
                got = 0;
                if (DB.iter_init(s, &a) && DB.arg_type(&a) == T_U32) {
                    DB.get_basic(&a, &code);
                    if (code == 0 && DB.next(&a) && DB.arg_type(&a) == T_ARR) { /* a{sv} 에서 uris (as) 의 첫째 */
                        DIter d;
                        DB.recurse(&a, &d);
                        while (DB.arg_type(&d) == T_DICT) {
                            DIter e, v;
                            const char *k = NULL;
                            DB.recurse(&d, &e);
                            DB.get_basic(&e, &k);
                            DB.next(&e);
                            if (k && !strcmp(k, "uris") && DB.arg_type(&e) == T_VAR) {
                                DB.recurse(&e, &v);
                                if (DB.arg_type(&v) == T_ARR) {
                                    DIter u;
                                    DB.recurse(&v, &u);
                                    const char *uri = NULL;
                                    if (DB.arg_type(&u) == T_STR) {
                                        DB.get_basic(&u, &uri);
                                        if (uri && uriToPath(uri, out, outn)) got = 1;
                                    }
                                }
                            }
                            DB.next(&d);
                        }
                    }
                }
            }
            DB.unref(s);
            if (got >= 0) break;
        }
    }
    return got < 0 ? 0 : got;
}

static int haveExe(const char *n) { /* PATH 에 있는지 */
    const char *p = getenv("PATH");
    if (!p) return 0;
    char buf[4096];
    while (*p) {
        const char *e = strchr(p, ':');
        size_t L = e ? (size_t)(e - p) : strlen(p);
        if (L && L < 3000) {
            snprintf(buf, sizeof buf, "%.*s/%s", (int)L, p, n);
            if (!access(buf, X_OK)) return 1;
        }
        p += L;
        if (*p) p++;
    }
    return 0;
}

/* 고른 경로를 표준 출력으로 내는 도구 (zenity · kdialog) — 셸 없이 */
static int toolPick(char *const argv[], char *out, size_t outn) {
    int fd[2];
    if (pipe(fd)) return 0;
    pid_t pid = fork();
    if (pid < 0) {
        close(fd[0]);
        close(fd[1]);
        return 0;
    }
    if (!pid) {
        dup2(fd[1], 1);
        close(fd[0]);
        close(fd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(fd[1]);
    size_t k = 0;
    ssize_t r;
    while (k + 1 < outn && (r = read(fd[0], out + k, outn - 1 - k)) > 0) k += (size_t)r;
    close(fd[0]);
    out[k] = 0;
    int st = 0;
    waitpid(pid, &st, 0);
    while (k && (out[k - 1] == '\n' || out[k - 1] == '\r')) out[--k] = 0;
    return WIFEXITED(st) && WEXITSTATUS(st) == 0 && k > 0;
}
#ifdef __APPLE__
/* 맥: AppleScript 의 choose file (프레임워크 링크 없이 osascript 로) · 기본 이름의 " 와 \ 는 지움 */
int jb_win_pick(int save, const char *defName, char *out, size_t outn) {
    char nm[512];
    size_t k = 0;
    for (const char *q = defName ? defName : ""; *q && k + 1 < sizeof nm; q++)
        if (*q != '"' && *q != '\\') nm[k++] = *q;
    nm[k] = 0;
    char sc[800];
    if (save) snprintf(sc, sizeof sc, "POSIX path of (choose file name default name \"%s\")", nm);
    else snprintf(sc, sizeof sc, "POSIX path of (choose file)");
    char *a[] = {"osascript", "-e", sc, NULL};
    return toolPick(a, out, outn);
}

static void macLang(char *out,
                    size_t n) { /* Finder 에서 연 앱에는 LANG 이 없음 → 시스템 설정의 첫 언어 (AppleLanguages) */
    char b[256];
    char *a[] = {"defaults", "read", "-g", "AppleLanguages", NULL};
    out[0] = 0;
    if (!toolPick(a, b, sizeof b)) return;
    char *q = strchr(b, '"');
    char *e = q ? strchr(q + 1, '"') : NULL;
    if (!q) {
        q = b;
        while (*q == '(' || *q == ' ' || *q == '\n') q++;
        e = q;
        while (*e && *e != ',' && *e != '\n') e++;
        q--;
    }
    if (e) snprintf(out, n, "%.*s", (int)(e - q - 1), q + 1);
    for (char *c = out; *c; c++)
        if (*c == '-' && strncmp(out, "zh", 2)) {
            *c = '_';
            break;
        }
}
#else
int jb_win_pick(int save, const char *defName, char *out,
                size_t outn) { /* 1 = 골랐음 · 0 = 취소 · -1 = 고르기 창이 없음 */
    if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) return -1; /* 화면 없는 곳 (서버 · 터미널) */
    int r = portalPick(save, defName, out, outn);
    if (r >= 0) return r;
    char fn[4200];
    snprintf(fn, sizeof fn, "--filename=%s", defName && *defName ? defName : "");
    if (haveExe("zenity")) {
        char ff[600] = "--file-filter=";
        if (jb_pick_exts && *jb_pick_exts) {
            size_t k = strlen(ff);
            const char *q = jb_pick_exts;
            while (*q && k < 560) {
                while (*q == '|' || *q == ' ' || *q == '*' || *q == '.') q++;
                if (!*q) break;
                k += snprintf(ff + k, sizeof ff - k, "%s*.", k > 14 ? " " : "");
                while (*q && *q != '|' && *q != ' ' && k < 590) ff[k++] = *q++;
                ff[k] = 0;
            }
        }
        int useF = ff[14] != 0;
        char *a[] = {"zenity",
                     "--file-selection",
                     save ? "--save" : "--title=열기",
                     save   ? "--confirm-overwrite"
                     : useF ? ff
                            : NULL,
                     save ? fn : NULL,
                     save && useF ? ff : NULL,
                     NULL};
        return toolPick(a, out, outn);
    }
    if (haveExe("kdialog")) {
        char *a[] = {"kdialog", save ? "--getsavefilename" : "--getopenfilename",
                     save && defName && *defName ? (char *)defName : ".", NULL};
        return toolPick(a, out, outn);
    }
    return -1;
}
#endif
static const char *sysLangStr(void) {
    const char *l = getenv("LC_ALL");
    if (!l || !*l) l = getenv("LC_MESSAGES");
    if (!l || !*l) l = getenv("LANG");
    if (!l) l = "";
#ifdef __APPLE__
    static char ml[64];
    static int got;
    if ((!*l || !strcmp(l, "C") || !strncmp(l, "C.", 2))) {
        if (!got) {
            got = 1;
            macLang(ml, sizeof ml);
        }
        if (*ml) l = ml;
    }
#endif
    return l;
}

void jb_sys_lang(char *out, int n) { /* jaw.Lang: LC_ALL · LC_MESSAGES · LANG 그대로 (맥은 없으면 시스템 설정) */
#ifdef JB_CONSOLE
    jbp_lang(out, (size_t)n);
    return;
#endif
    snprintf(out, (size_t)n, "%s", sysLangStr());
}

const char *jb_win_ui_lang(void) { /* LANG (ko_KR.UTF-8 …) → ko · ja · zh-CN · zh-TW · en */
    const char *l = sysLangStr();
    return !strncmp(l, "ko", 2)   ? "ko"
           : !strncmp(l, "ja", 2) ? "ja"
           : !strncmp(l, "zh", 2) ? (strstr(l, "TW") || strstr(l, "HK") ? "zh-TW" : "zh-CN")
                                  : "en";
}
#else
typedef int jb_winpick_unused;
#endif
