/* d01_state.c — 파일 도구 · 버전 확인 · 화면 글자 · 상태
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <richedit.h>
#include <richole.h>
#include <tom.h>
#include "../../runtime/src/exp.h" /* 시범적 기능 목록 (자동완성 딱지) */
#include <wincodec.h>
#include <mmsystem.h>
#include <wchar.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "../../sdk/jdh_plugin.h" /* 플러그인 (C DLL) 이 받는 JdhHost */
#include "../jbp.h" /* .jbp 묶음 (zip) · plugin.json */
#include "../../win/version.h" /* JDH_VERSION · JDH_PRODUCT (jdh.c · 설치 프로그램 · exe 버전 정보와 한 곳) */
#define JDH_WIDEN2(x) L##x
#define JDH_WIDEN(x) JDH_WIDEN2(x)
#define JDH_VER_W JDH_WIDEN(JDH_VERSION)

static int fileExists(const wchar_t *p) {
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static int dirExists(const wchar_t *p) {
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static void fail(const wchar_t *msg) { MessageBoxW(NULL, msg, L"JawBreaker Dev.", MB_OK | MB_ICONERROR); }

/* 컴파일러 보호: 플러그인 API 에는 검사 · 실행 · 빌드 (jdh · 실행기 · zig · SDK) 에 닿는 함수가 없음
 *   + 같은 프로세스의 플러그인이 컴파일러를 바꾸는 환경 변수 (JDH_ZIG · JDH_SDK · JDH_RUNTIME …) 를 고쳐도 자식 (jdh
 *     · run.bat …) 을 띄우기 직전에
 *   Dev. 가 처음 열렸을 때의 값으로 되돌림 (envSnap = 플러그인을 불러오기 전 · envGuard = CreateProcess 직전) */
static const wchar_t *const ENVKEEP[] = {L"JDH_ZIG",           L"JDH_SDK",          L"JDH_RUNTIME", L"JDH_SDL",
                                         L"JDH_HTML_TEMPLATE", L"JDH_APK_TEMPLATE", L"JDH_WASM",    L"JDH_WASM_OPT",
                                         L"JDH_GEN_ONLY",      L"JDH_HOME",         L"JDH_APK_KEY", L"JDH_UPDATE_URL"};
#define NENVKEEP ((int)(sizeof ENVKEEP / sizeof ENVKEEP[0]))
static wchar_t *ENVSNAP[NENVKEEP];
static int ENVSNAPPED;
static wchar_t ENVBAD[64];

static void envSnap(void) {
    for (int i = 0; i < NENVKEEP; i++) {
        wchar_t b[2048];
        DWORD n = GetEnvironmentVariableW(ENVKEEP[i], b, 2048);
        ENVSNAP[i] = n && n < 2048 ? _wcsdup(b) : NULL;
    }
    ENVSNAPPED = 1;
}

static int envGuard(void) { /* 되돌린 개수 (ENVBAD = 마지막 이름) */
    if (!ENVSNAPPED) return 0;
    int fixed = 0;
    for (int i = 0; i < NENVKEEP; i++) {
        wchar_t b[2048];
        DWORD n = GetEnvironmentVariableW(ENVKEEP[i], b, 2048);
        int has = n && n < 2048;
        if (has != (ENVSNAP[i] != NULL) || (has && wcscmp(b, ENVSNAP[i]))) {
            SetEnvironmentVariableW(ENVKEEP[i], ENVSNAP[i]);
            wcsncpy(ENVBAD, ENVKEEP[i], 63);
            ENVBAD[63] = 0;
            fixed++;
        }
    }
    return fixed;
}

/* bin\jdh.exe 를 실행 — show = 0: 창 없이 (출력을 out 에) · 1: 새 명령 창. 끝나면 1 (종료 코드는 code 에), 못
 * 띄웠거나 시간이 넘으면 0 */
static int runJdh(const wchar_t *dir, const wchar_t *args, int show, DWORD waitMs, char *out, DWORD outn, DWORD *code) {
    wchar_t exe[MAX_PATH];
    static wchar_t cmd[MAX_PATH + 128];
    _snwprintf(exe, MAX_PATH, L"%ls\\jdh.exe", dir);
    exe[MAX_PATH - 1] = 0;
    if (!fileExists(exe)) return 0;
    _snwprintf(cmd, MAX_PATH + 128, L"\"%ls\" %ls", exe, args);
    cmd[MAX_PATH + 127] = 0;
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof sa;
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;
    HANDLE rd = NULL, wr = NULL, nul = NULL;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    ZeroMemory(&pi, sizeof pi);
    if (!show) {
        if (!CreatePipe(&rd, &wr, &sa, 0)) return 0;
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING,
                          0, NULL);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = wr;
        si.hStdError = nul;
        si.hStdInput = nul;
    }
    envGuard();
    BOOL ok = CreateProcessW(exe, cmd, NULL, NULL, show ? FALSE : TRUE, show ? CREATE_NEW_CONSOLE : CREATE_NO_WINDOW,
                             NULL, NULL, &si, &pi);
    if (wr) CloseHandle(wr);
    if (nul && nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) {
        if (rd) CloseHandle(rd);
        return 0;
    }
    int done = WaitForSingleObject(pi.hProcess, waitMs) == WAIT_OBJECT_0;
    if (!done) TerminateProcess(pi.hProcess, 1);
    else if (code) GetExitCodeProcess(pi.hProcess, code);
    if (rd) {
        DWORD got = 0, avail = 0;
        if (out && outn) {
            out[0] = 0;
            if (done && PeekNamedPipe(rd, NULL, 0, NULL, &avail, NULL) && avail &&
                ReadFile(rd, out, outn - 1 < avail ? outn - 1 : avail, &got, NULL))
                out[got] = 0;
        }
        CloseHandle(rd);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return done;
}

/* 큰 판 (0.x) 만 받기 (설정 「기능」 · dev-settings majoronly=1): 두 버전의 앞 두 수 가 같으면 묻지 않음 */
static int UPD_MAJOR;
static int GLNOTE; /* glm.setGL 안내를 이미 보였음 */
/* 시범적 기능 (runtime/src/exp.h): EXP_ON = 이번에 켜진 값 (열 때 정해짐) · EXP_SET = 고른 값 (dev-settings
 * experimental= · 저장 및 재시작 뒤 적용) */
static int EXP_ON, EXP_SET;

static int verMajorSame(const char *a, const char *b) {
    int a0 = 0, a1 = 0, b0 = 0, b1 = 0;
    sscanf(a, "%d.%d", &a0, &a1);
    sscanf(b, "%d.%d", &b0, &b1);
    return a0 == b0 && a1 == b1;
}

/* 새 버전이 있으면 묻고 업데이트 — 업데이트했으면 1 (새 jbdev.exe 로 다시 시작해야 함) */
static int updWindow(const char *ver, int repair); /* 1 = 바꿨음 · 2 = 이 버전 건너뛰기 · 0 = 나중에 · 실패 */

static int checkUpdate(const wchar_t *dir) {
    wchar_t no[8];
    DWORD nn = GetEnvironmentVariableW(L"JDH_NO_UPDATE", no, 8);
    if (nn && nn < 8 && wcscmp(no, L"0")) return 0;
    char out[64];
    DWORD code = 0;
    if (!runJdh(dir, L"update --check", 0, 15000, out, sizeof out, &code) || code != 10) return 0;
    char ver[24];
    int n = 0;
    /* 0.9.3a 처럼 끝 글자까지 (전에는 a 를 버려 0.9.3 으로 보이고 건너뛴 0.9.3 과 섞였음) */
    for (; n < 23 && ((out[n] >= '0' && out[n] <= '9') || out[n] == '.' || (out[n] >= 'a' && out[n] <= 'z')); n++)
        ver[n] = out[n];
    ver[n] = 0;
    if (!n) return 0;
    if (UPD_MAJOR && verMajorSame(ver, JDH_VERSION)) return 0; /* 작은 판 (0.9.3 → 0.9.4 · 0.9.3a) 은 건너뜀 */
    /* "아니요" 로 건너뛴 버전: %APPDATA%\JDH\update-skip.txt */
    wchar_t app[MAX_PATH], skip[MAX_PATH];
    skip[0] = 0;
    DWORD an = GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH);
    if (an && an < MAX_PATH - 32) {
        _snwprintf(skip, MAX_PATH, L"%ls\\JDH", app);
        skip[MAX_PATH - 1] = 0;
        CreateDirectoryW(skip, NULL);
        _snwprintf(skip, MAX_PATH, L"%ls\\JDH\\update-skip.txt", app);
        skip[MAX_PATH - 1] = 0;
        HANDLE f = CreateFileW(skip, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            char old[24];
            DWORD got = 0;
            ReadFile(f, old, 23, &got, NULL);
            old[got] = 0;
            CloseHandle(f);
            if (!strcmp(old, ver)) return 0;
        }
    }
    int r = updWindow(ver, 0);
    if (r == 2 && skip[0]) {
        HANDLE f = CreateFileW(skip, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD w;
            WriteFile(f, ver, (DWORD)n, &w, NULL);
            CloseHandle(f);
        }
    }
    return r == 1;
}

/* ================= 화면 글자 (5개 언어) ================= */
enum { L_KO, L_EN, L_JA, L_ZHCN, L_ZHTW };

static int LANG = L_EN;
static const wchar_t *LANGCODE[5] = {L"ko", L"en", L"ja", L"zh-CN", L"zh-TW"};

typedef struct {
    int lang, ram, mono, askRun, sepCon;
} Cfg; /* sepCon = ▶ 의 콘솔을 따로 창으로 (끄면 로그 칸) */

static Cfg CFG = {-1, 0, 0, 0};
/* 자동 저장 (분 · 0 = 끔) · 앰비언트 음악 · 볼륨 (0 ~ 100) */
static int DIRSYNC = 3, AUTOSAVE = 2, AMBON, AMBVOL = 50, PROJVOL = 100, AMBOPEN, AMBPLAYING, AMBPAUSED;
static wchar_t AMBPATH[MAX_PATH];
/* ram = MB (0 = 자동) · mono = 테마 (0 기본 · 1 다크 · 2 라이트) */
static int ZOOM = 100; /* 코드 글자 크기 % (보기 → 글자 크게 · 작게 · Ctrl+휠 · dev-settings zoom=) */
#include "../jbdev_lang.h" /* enum S_… + TR[S_N][5] — 원본 editor/native/lang/<언어>.json → python3 tools/genlang.py */
#define T(k) TR[k][LANG]

static void pickLang(void) {
    LANGID id = GetUserDefaultUILanguage();
    WORD pri = PRIMARYLANGID(id), sub = SUBLANGID(id);
    LANG = pri == LANG_KOREAN     ? L_KO
           : pri == LANG_JAPANESE ? L_JA
           : pri == LANG_CHINESE
               ? (sub == SUBLANG_CHINESE_SIMPLIFIED || sub == SUBLANG_CHINESE_SINGAPORE ? L_ZHCN : L_ZHTW)
               : L_EN;
    wchar_t e[16];
    DWORD n = GetEnvironmentVariableW(L"JDH_LANG", e, 16); /* 시험용: ko · en · ja · zh-CN · zh-TW */
    if (CFG.lang >= 0) LANG = CFG.lang;
    if (n && n < 16)
        for (int i = 0; i < 5; i++)
            if (!wcscmp(e, LANGCODE[i])) LANG = i;
}

/* Windows 가 그리는 글자 (파일 창의 취소 · 검색 · 메시지 상자 단추 …) 도 JDH 의 언어로 — 그 언어 팩이 깔려 있을 때만
 * (없으면 Windows 의 언어) */
static void uiLangApply(void) {
    static const wchar_t *const LOC[5] = {L"ko-KR\0", L"en-US\0", L"ja-JP\0", L"zh-CN\0", L"zh-TW\0"};
    ULONG n = 0;
    SetThreadPreferredUILanguages(MUI_LANGUAGE_NAME, LOC[LANG], &n);
    /* 실행 · 빌드 (실행기 · jdh) 가 물려받음 → 라이브러리의 jdh_lang · jdh_tr */
    SetEnvironmentVariableW(L"JDH_LANG", LANGCODE[LANG]);
}

/* ================= 상태 ================= */
/* 단추: 머리 줄 (▶ 실행 · ■ · 검사 · ☰) · 탐색기 (＋ 파일 · ＋ 폴더) · 로그 (지우기) — 나머지는 ☰ 메뉴 */
/* 도구 막대 (☰ · 프로젝트 · ▶ · ✓ · ■ · ⚙) · 프로젝트 도구 창 (새 파일 · 새 폴더) · 실행 창 (지우기 · 숨기기) · 시작
 * 창 (새 프로젝트 · 열기) */
/* B_SHELL = ▶ 왼쪽 「셸 열기」 */
enum {
    B_RUN,
    B_STOP,
    B_CHECK,
    B_MENU,
    B_ADDFILE,
    B_ADDDIR,
    B_CLEAR,
    B_PROJ,
    B_SET,
    B_HIDE,
    B_WNEW,
    B_WOPEN,
    B_SHELL,
    B_DEBUG,
    B_DCONT,
    B_DOVER,
    B_DINTO,
    B_DOUT,
    B_RENAMEB,
    B_DELB,
    B_MOREB,
    B_MFILE,
    B_MEDIT,
    B_MVIEW,
    B_MSET,
    B_N
}; /* B_DEBUG = 🐞 · B_D* = 멈췄을 때 실행 창 머리의 계속 · 다음 줄 · 들어가기 · 나가기 */

enum {
    ID_BTN = 100,
    ID_TREE = 200,
    ID_EDIT,
    ID_LOG,
    ID_STATUS,
    ID_TAB,
    ID_AC,
    ID_PATH,
    ID_GUT,
    ID_M_NEWFILE = 300,
    ID_M_NEWDIR,
    ID_M_RENAME,
    ID_M_DELETE,
    ID_M_EXPLORE,
    ID_M_IMPORT,
    ID_M_ZIP,
    ID_IN_EDIT = 400,
    ID_IN_TYPE,
    ID_C_NEWFILE = 500,
    ID_C_NEWP,
    ID_C_OPEN,
    ID_C_SAVE,
    ID_C_CHECK,
    ID_C_HTML,
    ID_C_EXE,
    ID_C_APK,
    ID_C_RUNASK,
    ID_C_SETTINGS,
    ID_C_EXPLORE,
    ID_C_CLOSEP,
    ID_C_FORGET,
    ID_C_NEWPROG,
    ID_C_CONSOLE,
    ID_C_CNDECK,
    ID_C_CNNRO,
    ID_C_CNPSW,
    ID_C_CNPXB,
    ID_C_CNPPS,
    ID_C_SRVJB,
    ID_C_SRVNODE,
    ID_C_SRVPY,
    ID_C_PORT,
    ID_C_SRVPHP,
    ID_C_PICON,
    ID_C_PRENAME,
    ID_R_FIRST = 700,
    ID_D_FIRST = 600
};

#define WM_APP_OUT (WM_APP + 1) /* 자식의 출력 (lParam = wchar_t* · 받은 쪽이 free) */
#define WM_APP_END (WM_APP + 2) /* 자식이 끝남 (wParam = 종료 코드) */
#define TIMER_COLOR 1
#define TIMER_BGCOLOR 2 /* 화면 밖 줄을 조금씩 색칠 */
static void projTips(void);
static HWND hMain, hTree, hEdit, hLog, hTabs, hPath, hGut, hAc, hFind, hBtn[B_N];
static HFONT hFontUI, hFontCode, hFontBold, hFontBrand, hFontSmall, hFontLog, hFontPath, hFontEmoji, hFontIcon,
    hFontTitle;
static wchar_t STATUS[512]; /* 경로 줄 오른쪽의 알림 */
static int EXPL = 1, LOGV = 1, LOGH = 220; /* 프로젝트 도구 창 · 실행 창 보임 · 실행 창 높이 (화면 배율 전) */
static int DPI = 96;
#define SC(x) MulDiv((x), DPI, 96) /* 화면 배율 (125% · 150% …) 에 맞춘 크기 */
static wchar_t BINDIR[MAX_PATH],
    NATDIR[MAX_PATH]; /* jbdev.exe · jdh.exe 가 있는 곳 · 설명서 · 자동완성 목록이 있는 곳 */
static wchar_t PROJ[MAX_PATH]; /* 연 프로젝트 폴더 ("" = 없음) */
static int COLORING;
/* 탐색기 항목: lParam >= 0 → TPATHS · < 0 → 내장 설명서 DOCP[-lParam-1] · LP_DOCROOT = 설명서 묶음 */
#define LP_DOCROOT (-100000)
static wchar_t **TPATHS;
static int NTP;
static char *TISDIR; /* TISDIR[k] = 폴더 */
static wchar_t DOCP[32][MAX_PATH];
static int NDOC;
static HANDLE childProc, childJob;
static DWORD childStart;
/* SHOTSONLY = --shots: jdh 없이 창 그림만 */
static int SELFTEST, SHOTSONLY, EMUSHOT, MEMTEST, SOLO, SOLOSHOT; /* SOLO = 파일 하나만 연 편집기 */
static wchar_t
    SELFOUT[MAX_PATH]; /* EMUSHOT = --emushot: Emulator 플러그인 미리보기 · ▶ 를 탭 안에서 · 일시 정지 그림 (CI) */
static UINT WM_FINDMSG;

/* 열린 파일 (탭) */
/* ver = 고친 횟수 · lintVer = 검사한 ver (-1 = 못 함) · lintLn = 오류 줄 (0 = 없음) · lintGen = 그때의 LINTGEN */
typedef struct {
    wchar_t path[MAX_PATH];
    wchar_t *text;
    int dirty, ro, kind, pv;
    CHARRANGE sel;
    POINT scroll;
    int ver, lintVer, lintLn, lintGen;
    wchar_t lintMsg[160];
    char enc, crlf;
} Doc;

#define LINT_SAVE_MS 3000 /* 저장이 검사를 기다리는 가장 긴 시간 — 넘으면 먼저 저장하고 뒤에서 검사 */
/* kind: 0 = 글자 · 1 = 그림 · 2 = 소리 (읽기 전용 보기) · 3 = 플러그인 탭 (API II tabView · path = 탭 이름 · pv = PLV
 * 번호 + 1) */
static int lintable(int i);
/* 어느 파일이든 고치거나 창으로 돌아올 때 +1 — 다른 파일에 선언을 더했을 수 있으니 그 전의 「오류」 는 다시 검사 */
static int LINTGEN;
static int lintFresh(int i);
static int lintNow(int i, DWORD waitMs);
static void lintShown(int i);
static void lintStart(int i);
static void treeReload(void);
#define ISMEDIA(d) ((d).kind == 1 || (d).kind == 2)
#define MAXDOC 48
static Doc DOCS[MAXDOC];
static int NDOCS, CURD = -1;
static void plAcAppend(void);
static void plDocsAdd(void);
static void plFire(int ev, const wchar_t *arg);
static void acLoad(void);
static int PANON = -1; /* 보이는 플러그인 도구 창 (-1 = 없음) */
static int HIDEP[10]; /* API 2 hide: JDH_PANE_* 숨김 (JDH_PANE_RIGHT = 8 · 오른쪽 사이드바) */
static int MHIDE[16]; /* API 2 menuHide: JDH_M_* 숨김 */
static wchar_t PTSEL[32]; /* 고른 플러그인 테마 이름 (dev-settings ptheme= · "" = Dev. 테마) */

typedef struct {
    wchar_t icon[8], tip[128];
    JdhCmdFn fn;
    void *ud;
    HWND h;
} PlBtn; /* API 2 button */

static PlBtn PLB[8];
static int NPLB;
#define ID_PLB_FIRST 880

typedef struct {
    wchar_t exts[128];
    HWND h;
    int on, tab;
} PlView; /* API 2 view · tab = tabView (플러그인 탭) */

static PlView PLV[8];
static int NPLV;
static int plViewFor(int d);

typedef struct {
    wchar_t title[64], icon[8];
    HWND h;
} PlPanel; /* 플러그인 도구 창 (host->panel) */

static PlPanel PLP[8];
static int NPLP;
/* 왼쪽 줄 폴더 아이콘 아래 창 (host->below) · BELOWON = 쓸 수 있는 것 (플러그인 탭을 볼 때만 아이콘) · BELOWSHOW =
 * 프로젝트 자리에 띄움 */
static PlPanel PLW[4];
static int NPLW, BELOWON = -1, BELOWY, BELOWSHOW;
static int belowVis(void);
static void belowSync(void);
/* 오른쪽 사이드바 (host->side) · 보이는 것 · 폭 (배율 전) */
static PlPanel PLS[8];
static int NPLS, SIDEON = -1, SIDEW = 360,
                 SIDEMAX; /* SIDEMAX = 사이드바 전체화면 (편집기 · 탭 자리를 덮음 · 디버그 로그는 그대로 · 0.9.4) */

/* 플러그인 표시 설정 (host->option · dev-settings 의 popt=키:값) */
typedef struct {
    wchar_t key[48], label[96];
    int val, reg;
} PlOpt;

static PlOpt POPT[32];
static int NPOPT;

/* 플러그인 설정 단추 (host->setting · 0.9.5a · 설정 「기능」 탭) */
typedef struct {
    wchar_t label[64];
    void (*fn)(void *);
    void *ud;
} PlSet;

static PlSet PLSET[16];
static int NPLSET;

static PlOpt *poptFind(const wchar_t *k, int add) {
    for (int i = 0; i < NPOPT; i++)
        if (!wcscmp(POPT[i].key, k)) return &POPT[i];
    if (!add || NPOPT >= 32 || !*k) return NULL;
    PlOpt *o = &POPT[NPOPT++];
    memset(o, 0, sizeof *o);
    wcsncpy(o->key, k, 47);
    o->val = -1;
    return o;
}

static wchar_t SIDEOPEN[64]; /* dev-settings 의 sideopen= (다음에 열 때 펼쳐 둘 사이드바 제목) */

/* %APPDATA%\JDH\plugins\*.dll (dir 없음) · plugins\<id>\ (.jbp · plugin.json · name = id · title = 이름) */
typedef struct {
    wchar_t name[64], title[128], path[MAX_PATH], dir[MAX_PATH], parent[64], ver[32], range[56];
    int on, depth, orphan, verBad, pendDel;
    HMODULE mod;
    void (*stop)(void);
    /* 0.9.5a: ver = plugin.json version · range = 지원 Dev. 판 글 · verBad = 이 Dev. 판 밖 (-1 낮음 · 1 높음) · pendDel =
 * 다시 열 때 지움 */
} Plug;

static Plug PLG[32];
static int NPLG, NPLOAD;

static int plFind(const wchar_t *id) {
    for (int i = 0; i < NPLG; i++)
        if (!_wcsicmp(PLG[i].name, id)) return i;
    return -1;
}

typedef struct {
    wchar_t n[64], v[1024];
} REnv;

static REnv RENV[16];
static int NRENV;

/* ▶ · 🐞 실행 순간에만 */
static void runEnvApply(int on) {
    for (int i = 0; i < NRENV; i++) SetEnvironmentVariableW(RENV[i].n, on ? RENV[i].v : NULL);
}

static int SAFE;
static int plTrash(const wchar_t *path);
static void plListPath(wchar_t *o);
static void cmdImportant(HWND owner);
static void plPendSet(const wchar_t *name, int on);
static void plScan(void);
static void plSaveList(void);
static int cmdRepair(void);
static void plDir(wchar_t *o);
static void cmdPlApply(HWND owner);
static void recentAdd(const wchar_t *dir);
static void btnTexts(void);
static void showWelcome(int on);
static void layout(void);
