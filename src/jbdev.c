/* jbdev — JawBreaker Dev. (Windows 네이티브 에디터 · C / Win32 · HTML 을 쓰지 않음)
 *   화면: 위 = 단추 줄 · 왼쪽 = 프로젝트 탐색기 (폴더 · 파일) · 가운데 = 코드 칸 (색칠) · 아래 = 로그 칸
 *   프로젝트 = 디스크의 폴더 (project.jbs 가 있는 곳) — 파일을 바로 열고 저장함 (브라우저 저장 공간 없음)
 *   ▶ 실행 (F5) = 저장한 뒤 그 프로젝트의 run.bat (없으면 jdh run) — 출력 (print · 오류) 은 로그 칸에 · ■ 정지 = 그 프로그램을 끔 (자식까지)
 *   EXE 만들기 = jdh build exe · 새 프로젝트 = jdh new project
 *   화면 글자는 5개 언어 (ko · en · ja · zh-CN · zh-TW · Windows 표시 언어를 따름)
 *   열기 전에 새 버전이 있는지 확인 (jdh update --check · 5초 한도) → 있으면 "업데이트하시겠습니까?" 를 물음.
 *     업데이트 = jdh update --progress 를 창 없이 돌리며 진행 막대를 보임 (updWindow) · 이 버전 건너뛰기 = 그 버전은 다시 묻지 않음 · 나중에 = 다음에 다시 물음 · JDH_NO_UPDATE=1 이면 확인하지 않음.
 *   jbdev.exe [프로젝트 폴더] — 그 프로젝트를 엶 (없으면 지난번 프로젝트)
 *   jbdev.exe --selftest <프로젝트> <결과 이름> — 시험용: 열고 · 실행하고 · 끝나면 로그 (<결과>.log) 와 창 그림 (<결과>.bmp) 을 남기고 닫힘
 */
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
#include "../runtime/src/exp.h"   /* 시범적 기능 목록 (자동완성 딱지) */
#include <wincodec.h>
#include <mmsystem.h>
#include <wchar.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "../sdk/jdh_plugin.h"   /* 플러그인 (C DLL) 이 받는 JdhHost */
#include "jbp.h"                 /* .jbp 묶음 (zip) · plugin.json */
#include "../win/version.h"   /* JDH_VERSION · JDH_PRODUCT (jdh.c · 설치 프로그램 · exe 버전 정보와 한 곳) */
#define JDH_WIDEN2(x) L##x
#define JDH_WIDEN(x) JDH_WIDEN2(x)
#define JDH_VER_W JDH_WIDEN(JDH_VERSION)

static int fileExists(const wchar_t *p) { DWORD a = GetFileAttributesW(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static int dirExists(const wchar_t *p) { DWORD a = GetFileAttributesW(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static void fail(const wchar_t *msg) { MessageBoxW(NULL, msg, L"JawBreaker Dev.", MB_OK | MB_ICONERROR); }

/* 컴파일러 보호: 플러그인 API 에는 검사 · 실행 · 빌드 (jdh · 실행기 · zig · SDK) 에 닿는 함수가 없음
 *   + 같은 프로세스의 플러그인이 컴파일러를 바꾸는 환경 변수 (JDH_ZIG · JDH_SDK · JDH_RUNTIME …) 를 고쳐도 자식 (jdh · run.bat …) 을 띄우기 직전에
 *   Dev. 가 처음 열렸을 때의 값으로 되돌림 (envSnap = 플러그인을 불러오기 전 · envGuard = CreateProcess 직전) */
static const wchar_t *const ENVKEEP[] = {L"JDH_ZIG", L"JDH_SDK", L"JDH_RUNTIME", L"JDH_SDL", L"JDH_HTML_TEMPLATE", L"JDH_APK_TEMPLATE", L"JDH_WASM", L"JDH_WASM_OPT", L"JDH_GEN_ONLY", L"JDH_HOME", L"JDH_APK_KEY", L"JDH_UPDATE_URL"};
#define NENVKEEP ((int)(sizeof ENVKEEP / sizeof ENVKEEP[0]))
static wchar_t *ENVSNAP[NENVKEEP]; static int ENVSNAPPED; static wchar_t ENVBAD[64];
static void envSnap(void) {
    for (int i = 0; i < NENVKEEP; i++) { wchar_t b[2048]; DWORD n = GetEnvironmentVariableW(ENVKEEP[i], b, 2048); ENVSNAP[i] = n && n < 2048 ? _wcsdup(b) : NULL; }
    ENVSNAPPED = 1;
}
static int envGuard(void) {   /* 되돌린 개수 (ENVBAD = 마지막 이름) */
    if (!ENVSNAPPED) return 0;
    int fixed = 0;
    for (int i = 0; i < NENVKEEP; i++) {
        wchar_t b[2048]; DWORD n = GetEnvironmentVariableW(ENVKEEP[i], b, 2048); int has = n && n < 2048;
        if (has != (ENVSNAP[i] != NULL) || (has && wcscmp(b, ENVSNAP[i]))) { SetEnvironmentVariableW(ENVKEEP[i], ENVSNAP[i]); wcsncpy(ENVBAD, ENVKEEP[i], 63); ENVBAD[63] = 0; fixed++; }
    }
    return fixed;
}

/* bin\jdh.exe 를 실행 — show = 0: 창 없이 (출력을 out 에) · 1: 새 명령 창. 끝나면 1 (종료 코드는 code 에), 못 띄웠거나 시간이 넘으면 0 */
static int runJdh(const wchar_t *dir, const wchar_t *args, int show, DWORD waitMs, char *out, DWORD outn, DWORD *code) {
    wchar_t exe[MAX_PATH]; static wchar_t cmd[MAX_PATH + 128];
    _snwprintf(exe, MAX_PATH, L"%ls\\jdh.exe", dir); exe[MAX_PATH - 1] = 0;
    if (!fileExists(exe)) return 0;
    _snwprintf(cmd, MAX_PATH + 128, L"\"%ls\" %ls", exe, args); cmd[MAX_PATH + 127] = 0;
    SECURITY_ATTRIBUTES sa; sa.nLength = sizeof sa; sa.lpSecurityDescriptor = NULL; sa.bInheritHandle = TRUE;
    HANDLE rd = NULL, wr = NULL, nul = NULL;
    STARTUPINFOW si; PROCESS_INFORMATION pi; ZeroMemory(&si, sizeof si); si.cb = sizeof si; ZeroMemory(&pi, sizeof pi);
    if (!show) {
        if (!CreatePipe(&rd, &wr, &sa, 0)) return 0;
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
        si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = wr; si.hStdError = nul; si.hStdInput = nul;
    }
    envGuard(); BOOL ok = CreateProcessW(exe, cmd, NULL, NULL, show ? FALSE : TRUE, show ? CREATE_NEW_CONSOLE : CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    if (wr) CloseHandle(wr);
    if (nul && nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) { if (rd) CloseHandle(rd); return 0; }
    int done = WaitForSingleObject(pi.hProcess, waitMs) == WAIT_OBJECT_0;
    if (!done) TerminateProcess(pi.hProcess, 1);
    else if (code) GetExitCodeProcess(pi.hProcess, code);
    if (rd) {
        DWORD got = 0, avail = 0;
        if (out && outn) { out[0] = 0; if (done && PeekNamedPipe(rd, NULL, 0, NULL, &avail, NULL) && avail && ReadFile(rd, out, outn - 1 < avail ? outn - 1 : avail, &got, NULL)) out[got] = 0; }
        CloseHandle(rd);
    }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return done;
}
/* 큰 판 (0.x) 만 받기 (설정 「기능」 · dev-settings majoronly=1): 두 버전의 앞 두 수 가 같으면 묻지 않음 */
static int UPD_MAJOR;
static int GLNOTE;   /* glm.setGL 안내를 이미 보였음 */
static int EXP_ON, EXP_SET;   /* 시범적 기능 (runtime/src/exp.h): EXP_ON = 이번에 켜진 값 (열 때 정해짐) · EXP_SET = 고른 값 (dev-settings experimental= · 저장 및 재시작 뒤 적용) */
static int verMajorSame(const char *a, const char *b) {
    int a0 = 0, a1 = 0, b0 = 0, b1 = 0; sscanf(a, "%d.%d", &a0, &a1); sscanf(b, "%d.%d", &b0, &b1); return a0 == b0 && a1 == b1;
}
/* 새 버전이 있으면 묻고 업데이트 — 업데이트했으면 1 (새 jbdev.exe 로 다시 시작해야 함) */
static int updWindow(const char *ver, int repair);   /* 1 = 바꿨음 · 2 = 이 버전 건너뛰기 · 0 = 나중에 · 실패 */
static int checkUpdate(const wchar_t *dir) {
    wchar_t no[8]; DWORD nn = GetEnvironmentVariableW(L"JDH_NO_UPDATE", no, 8);
    if (nn && nn < 8 && wcscmp(no, L"0")) return 0;
    char out[64]; DWORD code = 0;
    if (!runJdh(dir, L"update --check", 0, 15000, out, sizeof out, &code) || code != 10) return 0;
    char ver[24]; int n = 0;
    for (; n < 23 && ((out[n] >= '0' && out[n] <= '9') || out[n] == '.' || (out[n] >= 'a' && out[n] <= 'z')); n++) ver[n] = out[n];   /* 0.9.3a 처럼 끝 글자까지 (전에는 a 를 버려 0.9.3 으로 보이고 건너뛴 0.9.3 과 섞였음) */
    ver[n] = 0; if (!n) return 0;
    if (UPD_MAJOR && verMajorSame(ver, JDH_VERSION)) return 0;   /* 작은 판 (0.9.3 → 0.9.4 · 0.9.3a) 은 건너뜀 */
    /* "아니요" 로 건너뛴 버전: %APPDATA%\JDH\update-skip.txt */
    wchar_t app[MAX_PATH], skip[MAX_PATH]; skip[0] = 0;
    DWORD an = GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH);
    if (an && an < MAX_PATH - 32) {
        _snwprintf(skip, MAX_PATH, L"%ls\\JDH", app); skip[MAX_PATH - 1] = 0; CreateDirectoryW(skip, NULL);
        _snwprintf(skip, MAX_PATH, L"%ls\\JDH\\update-skip.txt", app); skip[MAX_PATH - 1] = 0;
        HANDLE f = CreateFileW(skip, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) { char old[24]; DWORD got = 0; ReadFile(f, old, 23, &got, NULL); old[got] = 0; CloseHandle(f); if (!strcmp(old, ver)) return 0; }
    }
    int r = updWindow(ver, 0);
    if (r == 2 && skip[0]) {
        HANDLE f = CreateFileW(skip, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(f, ver, (DWORD)n, &w, NULL); CloseHandle(f); }
    }
    return r == 1;
}


/* ================= 화면 글자 (5개 언어) ================= */
enum { L_KO, L_EN, L_JA, L_ZHCN, L_ZHTW };
static int LANG = L_EN;
static const wchar_t *LANGCODE[5] = {L"ko", L"en", L"ja", L"zh-CN", L"zh-TW"};
typedef struct { int lang, ram, mono, askRun, sepCon; } Cfg;   /* sepCon = ▶ 의 콘솔을 따로 창으로 (끄면 로그 칸) */
static Cfg CFG = {-1, 0, 0, 0};
static int DIRSYNC = 3, AUTOSAVE = 2, AMBON, AMBVOL = 50, PROJVOL = 100, AMBOPEN, AMBPLAYING, AMBPAUSED; static wchar_t AMBPATH[MAX_PATH];   /* 자동 저장 (분 · 0 = 끔) · 앰비언트 음악 · 볼륨 (0 ~ 100) */
static int ZOOM = 100;   /* 코드 글자 크기 % (보기 → 글자 크게 · 작게 · Ctrl+휠 · dev-settings zoom=) */   /* ram = MB (0 = 자동) · mono = 테마 (0 기본 · 1 다크 · 2 라이트) */
#include "jbdev_lang.h"   /* enum S_… + TR[S_N][5] — 원본 editor/native/lang/<언어>.json → python3 tools/genlang.py */
#define T(k) TR[k][LANG]
static void pickLang(void) {
    LANGID id = GetUserDefaultUILanguage(); WORD pri = PRIMARYLANGID(id), sub = SUBLANGID(id);
    LANG = pri == LANG_KOREAN ? L_KO : pri == LANG_JAPANESE ? L_JA : pri == LANG_CHINESE ? (sub == SUBLANG_CHINESE_SIMPLIFIED || sub == SUBLANG_CHINESE_SINGAPORE ? L_ZHCN : L_ZHTW) : L_EN;
    wchar_t e[16]; DWORD n = GetEnvironmentVariableW(L"JDH_LANG", e, 16);   /* 시험용: ko · en · ja · zh-CN · zh-TW */
    if (CFG.lang >= 0) LANG = CFG.lang;
    if (n && n < 16) for (int i = 0; i < 5; i++) if (!wcscmp(e, LANGCODE[i])) LANG = i;
}
/* Windows 가 그리는 글자 (파일 창의 취소 · 검색 · 메시지 상자 단추 …) 도 JDH 의 언어로 — 그 언어 팩이 깔려 있을 때만 (없으면 Windows 의 언어) */
static void uiLangApply(void) {
    static const wchar_t *const LOC[5] = {L"ko-KR\0", L"en-US\0", L"ja-JP\0", L"zh-CN\0", L"zh-TW\0"};
    ULONG n = 0; SetThreadPreferredUILanguages(MUI_LANGUAGE_NAME, LOC[LANG], &n);
    SetEnvironmentVariableW(L"JDH_LANG", LANGCODE[LANG]);   /* 실행 · 빌드 (실행기 · jdh) 가 물려받음 → 라이브러리의 jdh_lang · jdh_tr */
}

/* ================= 상태 ================= */
/* 단추: 머리 줄 (▶ 실행 · ■ · 검사 · ☰) · 탐색기 (＋ 파일 · ＋ 폴더) · 로그 (지우기) — 나머지는 ☰ 메뉴 */
/* 도구 막대 (☰ · 프로젝트 · ▶ · ✓ · ■ · ⚙) · 프로젝트 도구 창 (새 파일 · 새 폴더) · 실행 창 (지우기 · 숨기기) · 시작 창 (새 프로젝트 · 열기) */
enum { B_RUN, B_STOP, B_CHECK, B_MENU, B_ADDFILE, B_ADDDIR, B_CLEAR, B_PROJ, B_SET, B_HIDE, B_WNEW, B_WOPEN, B_SHELL, B_DEBUG, B_DCONT, B_DOVER, B_DINTO, B_DOUT, B_RENAMEB, B_DELB, B_MOREB, B_MFILE, B_MEDIT, B_MVIEW, B_MSET, B_N };   /* B_DEBUG = 🐞 · B_D* = 멈췄을 때 실행 창 머리의 계속 · 다음 줄 · 들어가기 · 나가기 */   /* B_SHELL = ▶ 왼쪽 「셸 열기」 */
enum { ID_BTN = 100, ID_TREE = 200, ID_EDIT, ID_LOG, ID_STATUS, ID_TAB, ID_AC, ID_PATH, ID_GUT,
       ID_M_NEWFILE = 300, ID_M_NEWDIR, ID_M_RENAME, ID_M_DELETE, ID_M_EXPLORE, ID_M_IMPORT, ID_M_ZIP, ID_IN_EDIT = 400, ID_IN_TYPE,
       ID_C_NEWFILE = 500, ID_C_NEWP, ID_C_OPEN, ID_C_SAVE, ID_C_CHECK, ID_C_HTML, ID_C_EXE, ID_C_APK, ID_C_RUNASK, ID_C_SETTINGS, ID_C_EXPLORE, ID_C_CLOSEP, ID_C_FORGET, ID_C_NEWPROG, ID_C_CONSOLE, ID_C_CNDECK, ID_C_CNNRO, ID_C_CNPSW, ID_C_CNPXB, ID_C_CNPPS, ID_C_SRVJB, ID_C_SRVNODE, ID_C_SRVPY, ID_C_PORT, ID_C_SRVPHP, ID_C_PICON, ID_C_PRENAME,
       ID_R_FIRST = 700,
       ID_D_FIRST = 600 };
#define WM_APP_OUT (WM_APP + 1)   /* 자식의 출력 (lParam = wchar_t* · 받은 쪽이 free) */
#define WM_APP_END (WM_APP + 2)   /* 자식이 끝남 (wParam = 종료 코드) */
#define TIMER_COLOR 1
#define TIMER_BGCOLOR 2   /* 화면 밖 줄을 조금씩 색칠 */
static void projTips(void);
static HWND hMain, hTree, hEdit, hLog, hTabs, hPath, hGut, hAc, hFind, hBtn[B_N];
static HFONT hFontUI, hFontCode, hFontBold, hFontBrand, hFontSmall, hFontLog, hFontPath, hFontEmoji, hFontIcon, hFontTitle;
static wchar_t STATUS[512];                          /* 경로 줄 오른쪽의 알림 */
static int EXPL = 1, LOGV = 1, LOGH = 220;           /* 프로젝트 도구 창 · 실행 창 보임 · 실행 창 높이 (화면 배율 전) */
static int DPI = 96;
#define SC(x) MulDiv((x), DPI, 96)   /* 화면 배율 (125% · 150% …) 에 맞춘 크기 */
static wchar_t BINDIR[MAX_PATH], NATDIR[MAX_PATH];   /* jbdev.exe · jdh.exe 가 있는 곳 · 설명서 · 자동완성 목록이 있는 곳 */
static wchar_t PROJ[MAX_PATH];                       /* 연 프로젝트 폴더 ("" = 없음) */
static int COLORING;
/* 탐색기 항목: lParam >= 0 → TPATHS · < 0 → 내장 설명서 DOCP[-lParam-1] · LP_DOCROOT = 설명서 묶음 */
#define LP_DOCROOT (-100000)
static wchar_t **TPATHS; static int NTP; static char *TISDIR;   /* TISDIR[k] = 폴더 */
static wchar_t DOCP[32][MAX_PATH]; static int NDOC;
static HANDLE childProc, childJob;
static DWORD childStart;
static int SELFTEST, SHOTSONLY, EMUSHOT, MEMTEST, SOLO, SOLOSHOT;   /* SOLO = 파일 하나만 연 편집기 */ static wchar_t SELFOUT[MAX_PATH];   /* EMUSHOT = --emushot: Emulator 플러그인 미리보기 · ▶ 를 탭 안에서 · 일시 정지 그림 (CI) */   /* SHOTSONLY = --shots: jdh 없이 창 그림만 */
static UINT WM_FINDMSG;

/* 열린 파일 (탭) */
typedef struct { wchar_t path[MAX_PATH]; wchar_t *text; int dirty, ro, kind, pv; CHARRANGE sel; POINT scroll; int ver, lintVer, lintLn; wchar_t lintMsg[160]; char enc, crlf; } Doc;   /* ver = 고친 횟수 · lintVer = 검사한 ver (-1 = 못 함) · lintLn = 오류 줄 (0 = 없음) */
#define LINT_SAVE_MS 3000   /* 저장이 검사를 기다리는 가장 긴 시간 — 넘으면 먼저 저장하고 뒤에서 검사 */
static int lintable(int i); static int lintNow(int i, DWORD waitMs); static void lintShown(int i); static void lintStart(int i); static void treeReload(void);   /* kind: 0 = 글자 · 1 = 그림 · 2 = 소리 (읽기 전용 보기) · 3 = 플러그인 탭 (API II tabView · path = 탭 이름 · pv = PLV 번호 + 1) */
#define ISMEDIA(d) ((d).kind == 1 || (d).kind == 2)
#define MAXDOC 48
static Doc DOCS[MAXDOC]; static int NDOCS, CURD = -1;
static void plAcAppend(void); static void plDocsAdd(void); static void plFire(int ev, const wchar_t *arg); static void acLoad(void);
static int PANON = -1;   /* 보이는 플러그인 도구 창 (-1 = 없음) */
static int HIDEP[10];     /* API 2 hide: JDH_PANE_* 숨김 (JDH_PANE_RIGHT = 8 · 오른쪽 사이드바) */
static int MHIDE[16];     /* API 2 menuHide: JDH_M_* 숨김 */
static wchar_t PTSEL[32]; /* 고른 플러그인 테마 이름 (dev-settings ptheme= · "" = Dev. 테마) */
typedef struct { wchar_t icon[8], tip[128]; JdhCmdFn fn; void *ud; HWND h; } PlBtn;   /* API 2 button */
static PlBtn PLB[8]; static int NPLB;
#define ID_PLB_FIRST 880
typedef struct { wchar_t exts[128]; HWND h; int on, tab; } PlView;   /* API 2 view · tab = tabView (플러그인 탭) */
static PlView PLV[8]; static int NPLV;
static int plViewFor(int d);
typedef struct { wchar_t title[64], icon[8]; HWND h; } PlPanel;   /* 플러그인 도구 창 (host->panel) */
static PlPanel PLP[8]; static int NPLP;
static PlPanel PLW[4]; static int NPLW, BELOWON = -1, BELOWY, BELOWSHOW;   /* 왼쪽 줄 폴더 아이콘 아래 창 (host->below) · BELOWON = 쓸 수 있는 것 (플러그인 탭을 볼 때만 아이콘) · BELOWSHOW = 프로젝트 자리에 띄움 */
static int belowVis(void); static void belowSync(void);
static PlPanel PLS[8]; static int NPLS, SIDEON = -1, SIDEW = 360, SIDEMAX;   /* SIDEMAX = 사이드바 전체화면 (편집기 · 탭 자리를 덮음 · 디버그 로그는 그대로 · 0.9.4) */   /* 오른쪽 사이드바 (host->side) · 보이는 것 · 폭 (배율 전) */
typedef struct { wchar_t key[48], label[96]; int val, reg; } PlOpt;   /* 플러그인 표시 설정 (host->option · dev-settings 의 popt=키:값) */
static PlOpt POPT[32]; static int NPOPT;
typedef struct { wchar_t label[64]; void (*fn)(void *); void *ud; } PlSet;   /* 플러그인 설정 단추 (host->setting · 0.9.5a · 설정 「기능」 탭) */
static PlSet PLSET[16]; static int NPLSET;
static PlOpt *poptFind(const wchar_t *k, int add) { for (int i = 0; i < NPOPT; i++) if (!wcscmp(POPT[i].key, k)) return &POPT[i]; if (!add || NPOPT >= 32 || !*k) return NULL; PlOpt *o = &POPT[NPOPT++]; memset(o, 0, sizeof *o); wcsncpy(o->key, k, 47); o->val = -1; return o; }
static wchar_t SIDEOPEN[64];   /* dev-settings 의 sideopen= (다음에 열 때 펼쳐 둘 사이드바 제목) */
typedef struct { wchar_t name[64], title[128], path[MAX_PATH], dir[MAX_PATH], parent[64], ver[32], range[56]; int on, depth, orphan, verBad, pendDel; HMODULE mod; void (*stop)(void); } Plug;   /* 0.9.5a: ver = plugin.json version · range = 지원 Dev. 판 글 · verBad = 이 Dev. 판 밖 (-1 낮음 · 1 높음) · pendDel = 다시 열 때 지움 */   /* %APPDATA%\JDH\plugins\*.dll (dir 없음) · plugins\<id>\ (.jbp · plugin.json · name = id · title = 이름) */
static Plug PLG[32]; static int NPLG, NPLOAD;
static int plFind(const wchar_t *id) { for (int i = 0; i < NPLG; i++) if (!_wcsicmp(PLG[i].name, id)) return i; return -1; }
typedef struct { wchar_t n[64], v[1024]; } REnv; static REnv RENV[16]; static int NRENV;
static void runEnvApply(int on) { for (int i = 0; i < NRENV; i++) SetEnvironmentVariableW(RENV[i].n, on ? RENV[i].v : NULL); }   /* ▶ · 🐞 실행 순간에만 */
static int SAFE; static int plTrash(const wchar_t *path); static void plListPath(wchar_t *o); static void cmdImportant(HWND owner);
static void plPendSet(const wchar_t *name, int on); static void plScan(void); static void plSaveList(void); static int cmdRepair(void); static void plDir(wchar_t *o); static void cmdPlApply(HWND owner);
static void recentAdd(const wchar_t *dir); static void btnTexts(void); static void showWelcome(int on); static void layout(void);

/* ================= 모양 — 웹 판 에디터와 같은 색 (컬러 · 흑백) ================= */
typedef struct { COLORREF bg, panel, panel2, line, text, dim, accent, deep, accent2; } Theme;
#if 0
static const Theme TH_COLOR_UNUSED = {RGB(0, 0, 12), RGB(1, 1, 20), RGB(3, 3, 30), RGB(11, 11, 56), RGB(233, 230, 245), RGB(140, 135, 166), RGB(92, 104, 255), RGB(0, 0, 159), RGB(42, 52, 224)};
#endif
/* IntelliJ IDEA (New UI · Dark) 의 회색 계열 — bg = 편집기 · panel = 도구 창 · 막대 · panel2 = 칸 · 강조 · line = 나눔 줄 · deep = 테두리 · 주 단추 · accent2 = 고른 줄 */
static const Theme TH_DARK = {RGB(7, 7, 8), RGB(13, 13, 15), RGB(26, 27, 30), RGB(7, 7, 8), RGB(214, 216, 221), RGB(112, 116, 124), RGB(200, 202, 208), RGB(52, 54, 60), RGB(38, 40, 44)};   /* 더 어둡게 (바탕 14 → 7 · 칸 22 → 13) */
static const Theme TH_LIGHT = {RGB(255, 255, 255), RGB(246, 247, 249), RGB(222, 224, 229), RGB(235, 236, 240), RGB(28, 29, 33), RGB(104, 108, 122), RGB(40, 42, 48), RGB(64, 66, 74), RGB(214, 216, 222)};
static const Theme TH_MONO = {RGB(30, 31, 34), RGB(43, 45, 48), RGB(57, 59, 64), RGB(30, 31, 34), RGB(223, 225, 229), RGB(134, 138, 145), RGB(206, 208, 214), RGB(78, 81, 87), RGB(67, 69, 74)};
static Theme TH;
static int themeNow(void); static int themeLight(void);
/* 글자 색 (구문 · 로그): 어두운 테마 = 원래 JawBreaker 색 · 라이트 = 흰 바탕에서 읽히는 짙은 색 */
typedef struct { COLORREF mint, red, pink, yellow, violet, blue, orange, ts, com, code; } SynCol;
static const SynCol SY_DARK = {RGB(77, 226, 180), RGB(255, 107, 107), RGB(255, 93, 143), RGB(255, 209, 102), RGB(182, 156, 255), RGB(108, 182, 255), RGB(255, 166, 107), RGB(93, 88, 121), RGB(111, 106, 138), RGB(233, 230, 245)};
static const SynCol SY_LIGHT = {RGB(10, 135, 100), RGB(214, 40, 40), RGB(208, 36, 100), RGB(168, 104, 0), RGB(104, 64, 214), RGB(20, 110, 200), RGB(196, 96, 20), RGB(150, 150, 168), RGB(128, 128, 150), RGB(28, 29, 33)};
static SynCol SY;
typedef struct { wchar_t name[32]; int light; Theme th; SynCol sy; } PlTheme;   /* API 2 theme() */
static PlTheme PTH[16]; static int NPTH;
#define CR_MINT SY.mint
#define CR_RED SY.red
#define CR_PINK SY.pink
#define CR_YELLOW SY.yellow
#define CR_VIOLET SY.violet
#define CR_BLUE SY.blue
#define CR_ORANGE SY.orange
#define CR_TS SY.ts
#define CR_COM SY.com
#define CR_CODE SY.code   /* 코드 · 로그의 보통 글자 */
static HBRUSH brBg, brPanel, brPanel2;
static COLORREF mix(COLORREF a, COLORREF b, int t) {   /* a 에서 b 쪽으로 t/256 */
    return RGB((GetRValue(a) * (256 - t) + GetRValue(b) * t) >> 8, (GetGValue(a) * (256 - t) + GetGValue(b) * t) >> 8, (GetBValue(a) * (256 - t) + GetBValue(b) * t) >> 8);
}
/* 설정 (☰ → 설정): 언어 · 램 한도 · UI · 실행 전 저장 묻기 — %APPDATA%\JDH\dev-settings.txt */
static const wchar_t *LANGNAME[5] = {L"한국어", L"English", L"日本語", L"简体中文", L"繁體中文"};
static int appPath(const wchar_t *name, wchar_t *out) {
    wchar_t app[MAX_PATH]; DWORD an = GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH); if (!an || an >= MAX_PATH - 60) return 0;
    _snwprintf(out, MAX_PATH, L"%ls\\JDH", app); CreateDirectoryW(out, NULL);
    _snwprintf(out, MAX_PATH, L"%ls\\JDH\\%ls", app, name); out[MAX_PATH - 1] = 0; return 1;
}
/* 편집기 · 로그 글꼴 (설정 → 표시 → 편집기 글꼴) — BSTR 꼴 (앞에 바이트 수 · TOM SetName 에 그대로) · 가져온 글꼴 = %APPDATA%\\JDH\\fonts */
static struct { UINT32 n; wchar_t s[LF_FACESIZE]; } CODEF_B = {16, L"Consolas"};
#define CODEFACE CODEF_B.s
static void codeFaceSet(const wchar_t *f) { if (!f || !*f) f = L"Consolas"; wcsncpy(CODEF_B.s, f, LF_FACESIZE - 1); CODEF_B.s[LF_FACESIZE - 1] = 0; CODEF_B.n = (UINT32)(wcslen(CODEF_B.s) * 2); }
static int appPath(const wchar_t *name, wchar_t *out);
static int fontFamily(const wchar_t *path, wchar_t *out) {   /* 글꼴 파일의 이름 (name 표 · nameID 1 · Windows 판 영어 먼저) — .ttf · .otf · .ttc (첫 글꼴) */
    out[0] = 0; HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD sz = GetFileSize(f, NULL), n = 0; if (sz < 12 || sz > (64u << 20)) { CloseHandle(f); return 0; }
    unsigned char *b = malloc(sz); if (!b) { CloseHandle(f); return 0; } ReadFile(f, b, sz, &n, NULL); CloseHandle(f); if (n != sz) { free(b); return 0; }
    #define U16(o) ((unsigned)b[o] << 8 | b[(o) + 1])
    #define U32(o) ((unsigned)b[o] << 24 | (unsigned)b[(o) + 1] << 16 | (unsigned)b[(o) + 2] << 8 | b[(o) + 3])
    unsigned base = 0; if (!memcmp(b, "ttcf", 4) && sz >= 16) base = U32(12);
    int ok = 0;
    if (base + 12 <= sz) { unsigned nt = U16(base + 4);
        for (unsigned t = 0; t < nt && base + 12 + t * 16 + 16 <= sz; t++) { unsigned e = base + 12 + t * 16; if (memcmp(b + e, "name", 4)) continue;
            unsigned o = U32(e + 8); if (o + 6 > sz) break; unsigned cnt = U16(o + 2), so = o + U16(o + 4); int best = -1;
            for (unsigned r = 0; r < cnt && o + 6 + r * 12 + 12 <= sz; r++) { unsigned q = o + 6 + r * 12; if (U16(q + 6) != 1) continue;
                int sc = U16(q) == 3 ? (U16(q + 4) == 0x409 ? 3 : 2) : U16(q) == 1 ? 1 : 0; if (sc <= best) continue;
                unsigned L = U16(q + 8), s0 = so + U16(q + 10); if (s0 + L > sz) continue;
                int k = 0; if (U16(q) == 3) { for (unsigned i = 0; i + 1 < L && k < LF_FACESIZE - 1; i += 2) out[k++] = (wchar_t)U16(s0 + i); }
                else for (unsigned i = 0; i < L && k < LF_FACESIZE - 1; i++) out[k++] = b[s0 + i];
                out[k] = 0; if (k) { best = sc; ok = 1; } }
            break; } }
    #undef U16
    #undef U32
    free(b); return ok;
}
static void fontsLoadAll(void) {   /* 가져온 글꼴을 이 프로세스에만 (FR_PRIVATE · Windows 에 설치하지 않음) */
    wchar_t d[MAX_PATH], q[MAX_PATH]; if (!appPath(L"fonts", d)) return; CreateDirectoryW(d, NULL);
    _snwprintf(q, MAX_PATH, L"%ls\\*", d); q[MAX_PATH - 1] = 0; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(q, &fd); if (h == INVALID_HANDLE_VALUE) return;
    do { const wchar_t *x = wcsrchr(fd.cFileName, L'.'); if (!x || (_wcsicmp(x, L".ttf") && _wcsicmp(x, L".otf") && _wcsicmp(x, L".ttc"))) continue;
        wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\%ls", d, fd.cFileName); p[MAX_PATH - 1] = 0; AddFontResourceExW(p, FR_PRIVATE, 0); } while (FindNextFileW(h, &fd));
    FindClose(h);
}
static void cfgLoad(void) {
    wchar_t p[MAX_PATH]; if (!appPath(L"dev-settings.txt", p)) return;
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return;
    static char b[8192]; DWORD n = 0; ReadFile(f, b, sizeof b - 1, &n, NULL); CloseHandle(f); b[n] = 0;
    for (char *ln = strtok(b, "\r\n"); ln; ln = strtok(NULL, "\r\n")) {
        char *eq = strchr(ln, '='); if (!eq) continue; *eq++ = 0;
        if (!strcmp(ln, "lang")) { for (int i = 0; i < 5; i++) { char c[8]; WideCharToMultiByte(CP_UTF8, 0, LANGCODE[i], -1, c, 8, NULL, NULL); if (!strcmp(eq, c)) CFG.lang = i; } }
        else if (!strcmp(ln, "ram")) { int v = atoi(eq); CFG.ram = !strcmp(eq, "auto") ? 0 : v <= 0 ? 8192 : v < 128 ? 128 : v > 8192 ? 8192 : v / 128 * 128; }   /* MB (0 = 자동 · 예전의 0 = 무제한 → 8192) */
        else if (!strcmp(ln, "theme")) { int v = atoi(eq); CFG.mono = v >= 0 && v <= 2 ? v : 0; }
        else if (!strcmp(ln, "zoom")) { int v = atoi(eq); ZOOM = v < 50 ? 50 : v > 300 ? 300 : v; }
        else if (!strcmp(ln, "runask")) CFG.askRun = atoi(eq) != 0;
        else if (!strcmp(ln, "sepcon")) CFG.sepCon = atoi(eq) != 0;
        else if (!strcmp(ln, "majoronly")) UPD_MAJOR = atoi(eq) != 0;
        else if (!strcmp(ln, "glnote")) GLNOTE = atoi(eq) != 0;
        else if (!strcmp(ln, "autosave")) { int v = atoi(eq); AUTOSAVE = v < 0 ? 0 : v > 60 ? 60 : v; }
        else if (!strcmp(ln, "dirsync")) { int v = atoi(eq); DIRSYNC = v < 0 ? 0 : v > 600 ? 600 : v; }
        else if (!strcmp(ln, "ambient")) { MultiByteToWideChar(CP_UTF8, 0, eq, -1, AMBPATH, MAX_PATH); AMBPATH[MAX_PATH - 1] = 0; }
        else if (!strcmp(ln, "ambon")) AMBON = atoi(eq) != 0;
        else if (!strcmp(ln, "ambvol")) { int v = atoi(eq); AMBVOL = v < 0 ? 0 : v > 100 ? 100 : v; }
        else if (!strcmp(ln, "projvol")) { int v = atoi(eq); PROJVOL = v < 0 ? 0 : v > 100 ? 100 : v; }
        else if (!strcmp(ln, "experimental")) EXP_ON = EXP_SET = atoi(eq) != 0;
        else if (!strcmp(ln, "codefont")) { wchar_t f[LF_FACESIZE]; MultiByteToWideChar(CP_UTF8, 0, eq, -1, f, LF_FACESIZE); f[LF_FACESIZE - 1] = 0; codeFaceSet(f); }
        else if (!strcmp(ln, "ptheme")) { MultiByteToWideChar(CP_UTF8, 0, eq, -1, PTSEL, 32); PTSEL[31] = 0; }
        else if (!strcmp(ln, "sidew")) { int v = atoi(eq); SIDEW = v < 220 ? 220 : v > 1200 ? 1200 : v; }
        else if (!strcmp(ln, "sideopen")) { MultiByteToWideChar(CP_UTF8, 0, eq, -1, SIDEOPEN, 64); SIDEOPEN[63] = 0; }
        else if (!strcmp(ln, "popt")) { char *c = strrchr(eq, ':'); if (c) { *c = 0; wchar_t k[48]; MultiByteToWideChar(CP_UTF8, 0, eq, -1, k, 48); k[47] = 0; PlOpt *o = poptFind(k, 1); if (o) o->val = atoi(c + 1) != 0; } }
    }
}
static void cfgSave(void) {
    wchar_t p[MAX_PATH]; if (!appPath(L"dev-settings.txt", p)) return;
    static char b[8192]; char lc[8] = "", rv[16], pt[100] = "", so[200] = ""; WideCharToMultiByte(CP_UTF8, 0, PTSEL, -1, pt, 100, NULL, NULL);
    if (SIDEON >= 0 && SIDEON < NPLS) WideCharToMultiByte(CP_UTF8, 0, PLS[SIDEON].title, -1, so, 200, NULL, NULL); else if (!NPLS) WideCharToMultiByte(CP_UTF8, 0, SIDEOPEN, -1, so, 200, NULL, NULL);   /* 플러그인이 안 불렸으면 (안전 모드 등) 예전 값을 그대로 */ if (CFG.lang >= 0) WideCharToMultiByte(CP_UTF8, 0, LANGCODE[CFG.lang], -1, lc, 8, NULL, NULL);
    if (CFG.ram) snprintf(rv, sizeof rv, "%d", CFG.ram); else strcpy(rv, "auto");
    int n = snprintf(b, sizeof b, "lang=%s\r\nram=%s\r\nrunask=%d\r\ntheme=%d\r\nsepcon=%d\r\nmajoronly=%d\r\nexperimental=%d\r\nptheme=%s\r\nsidew=%d\r\nsideopen=%s\r\nzoom=%d\r\nglnote=%d\r\n", lc, rv, CFG.askRun, CFG.mono, CFG.sepCon, UPD_MAJOR, EXP_SET, pt, SIDEW, so, ZOOM, GLNOTE);
    { char ap[MAX_PATH * 3] = ""; WideCharToMultiByte(CP_UTF8, 0, AMBPATH, -1, ap, sizeof ap, NULL, NULL); ap[sizeof ap - 1] = 0;
      n += snprintf(b + n, sizeof b - n, "autosave=%d\r\ndirsync=%d\r\nambient=%s\r\nambon=%d\r\nambvol=%d\r\nprojvol=%d\r\n", AUTOSAVE, DIRSYNC, ap, AMBON, AMBVOL, PROJVOL); }
    { char cf[LF_FACESIZE * 3]; WideCharToMultiByte(CP_UTF8, 0, CODEFACE, -1, cf, sizeof cf, NULL, NULL); cf[sizeof cf - 1] = 0; n += snprintf(b + n, sizeof b - n, "codefont=%s\r\n", cf); }
    for (int i = 0; i < NPOPT && n < (int)sizeof b - 200; i++) if (POPT[i].val >= 0) { char k[160]; WideCharToMultiByte(CP_UTF8, 0, POPT[i].key, -1, k, 160, NULL, NULL); n += snprintf(b + n, sizeof b - n, "popt=%s:%d\r\n", k, POPT[i].val); }
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) return;
    DWORD w; WriteFile(f, b, (DWORD)n, &w, NULL); CloseHandle(f);
}
/* 지금 테마 번호: 고른 플러그인 테마가 불러와져 있으면 3 + k · 아니면 CFG.mono (안전 모드 · 꺼진 플러그인 = 원래 테마) */
static int themeNow(void) { if (PTSEL[0]) for (int k = 0; k < NPTH; k++) if (!wcscmp(PTH[k].name, PTSEL)) return 3 + k; return CFG.mono; }
static int themeLight(void) { int t = themeNow(); return t == 2 || (t >= 3 && PTH[t - 3].light); }
static void themeSet(int t) {   /* 0 기본 (IntelliJ 회색) · 1 더 어두운 다크 · 2 라이트 · 3 + k = 플러그인 테마 */
    if (t >= 3 && t - 3 < NPTH) { TH = PTH[t - 3].th; SY = PTH[t - 3].sy; }
    else { TH = t == 1 ? TH_DARK : t == 2 ? TH_LIGHT : TH_MONO; SY = t == 2 ? SY_LIGHT : SY_DARK; }
    if (brBg) { DeleteObject(brBg); DeleteObject(brPanel); DeleteObject(brPanel2); }
    brBg = CreateSolidBrush(TH.bg); brPanel = CreateSolidBrush(TH.panel); brPanel2 = CreateSolidBrush(TH.panel2);
}
/* 창 제목 줄도 어둡게 (Windows 10 1809+ · 없으면 그대로) */
static void darkTitle(HWND h) {
    typedef HRESULT (WINAPI *DwmSet)(HWND, DWORD, LPCVOID, DWORD);
    static DwmSet f; static int tried; if (!tried) { HMODULE m = LoadLibraryW(L"dwmapi.dll"); if (m) f = (DwmSet)(void *)GetProcAddress(m, "DwmSetWindowAttribute"); tried = 1; }
    BOOL on = !themeLight(); if (f && f(h, 20, &on, sizeof on) != S_OK) f(h, 19, &on, sizeof on);
}
static void darkScroll(HWND h) {   /* 어두운 스크롤 막대 (Windows 10+) */
    typedef HRESULT (WINAPI *SetTheme)(HWND, LPCWSTR, LPCWSTR);
    static SetTheme f; static int tried; if (!tried) { HMODULE m = LoadLibraryW(L"uxtheme.dll"); if (m) f = (SetTheme)(void *)GetProcAddress(m, "SetWindowTheme"); tried = 1; }
    if (f) f(h, themeLight() ? L"Explorer" : L"DarkMode_Explorer", NULL);
}
static void fillRect(HDC dc, int x, int y, int w, int h, COLORREF c) { RECT r = {x, y, x + w, y + h}; HBRUSH b = CreateSolidBrush(c); FillRect(dc, &r, b); DeleteObject(b); }
static void roundRect(HDC dc, int x, int y, int w, int h, int rad, COLORREF fill, COLORREF edge) {
    HBRUSH b = CreateSolidBrush(fill); HPEN pn = CreatePen(PS_SOLID, 1, edge); HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pn);
    RoundRect(dc, x, y, x + w, y + h, rad, rad); SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(pn);
}
static void textAt(HDC dc, HFONT f, COLORREF c, int x, int y, int w, int h, const wchar_t *t, UINT fmt) {
    HGDIOBJ o = SelectObject(dc, f); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, c); RECT r = {x, y, x + w, y + h};
    DrawTextW(dc, t, -1, &r, fmt | DT_NOPREFIX); SelectObject(dc, o);
}
static int textW(HDC dc, HFONT f, const wchar_t *t) { HGDIOBJ o = SelectObject(dc, f); SIZE z; GetTextExtentPoint32W(dc, t, (int)wcslen(t), &z); SelectObject(dc, o); return z.cx; }

static void status(const wchar_t *fmt, ...) { va_list ap; va_start(ap, fmt); _vsnwprintf(STATUS, 512, fmt, ap); va_end(ap); STATUS[511] = 0; if (hPath) InvalidateRect(hPath, NULL, FALSE); }
/* 로그 칸 — 웹 판처럼 줄마다 시각 (흐리게) · 색 (✖ = 빨강 · 편집기 알림 = 민트 · 프로그램 출력 = 글자색) */
static int LOGBOL = 1; static COLORREF LOGCOL;
/* 링크 [[주소|색]]: 실행기가 터미널 링크 (ESC]8;;주소 ESC\\ · ESC[38;2;r;g;bm) 로 찍음 → 그 색 · 밑줄 · 누르면 브라우저 (EN_LINK) */
static COLORREF LOGLC; static int LOGLCON; static wchar_t *LOGURL;
typedef struct { LONG a, b; wchar_t *url; } LogLk;
static LogLk *LKS; static int NLK, CAPLK;
static void logPut(const wchar_t *t, int n, COLORREF c) {
    if (n <= 0) return;
    GETTEXTLENGTHEX gl = {GTL_NUMCHARS | GTL_PRECISE, 1200};   /* 글자 자리 (줄바꿈 = 1) — GetWindowTextLength 는 \r\n 을 2 로 셈 */
    int L = (int)SendMessageW(hLog, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0); SendMessageW(hLog, EM_SETSEL, L, L);
    CHARFORMAT2W cf; ZeroMemory(&cf, sizeof cf); cf.cbSize = sizeof cf; cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE | CFM_BOLD | CFM_ITALIC | CFM_LINK | CFM_UNDERLINE; cf.crTextColor = LOGLCON ? LOGLC : c;
    if (LOGURL) cf.dwEffects = CFE_LINK | CFE_UNDERLINE; else if (LOGLCON) cf.dwEffects = CFE_UNDERLINE;
    if (LOGURL && NLK && LKS[NLK - 1].b == L && !wcscmp(LKS[NLK - 1].url, LOGURL)) LKS[NLK - 1].b = L + n;   /* 나뉘어 온 같은 링크는 하나로 */
    else if (LOGURL) { if (NLK == CAPLK) { CAPLK = CAPLK ? CAPLK * 2 : 16; LKS = realloc(LKS, sizeof(LogLk) * CAPLK); } LKS[NLK].a = L; LKS[NLK].b = L + n; LKS[NLK].url = _wcsdup(LOGURL); NLK++; }
    wcscpy(cf.szFaceName, CODEFACE); cf.yHeight = 13 * 15;   /* 줄마다 글꼴 · 크기를 다시 정함 (이모지 뒤에 글꼴이 바뀌지 않게) */
    SendMessageW(hLog, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    wchar_t *b = malloc((n + 1) * sizeof(wchar_t)); memcpy(b, t, n * sizeof(wchar_t)); b[n] = 0; SendMessageW(hLog, EM_REPLACESEL, FALSE, (LPARAM)b); free(b);
}
static void logSeg(const wchar_t *t, int n) {
    int i = 0, st = 0;
    while (i < n) {
        if (t[i] != 27) { i++; continue; }
        logPut(t + st, i - st, LOGCOL);
        if (i + 1 < n && t[i + 1] == L']') {   /* OSC: ESC ] … (ESC \\ 또는 BEL) */
            int j = i + 2; while (j < n && t[j] != 7 && !(t[j] == 27 && j + 1 < n && t[j + 1] == L'\\')) j++;
            if (j - (i + 2) >= 3 && t[i + 2] == L'8' && t[i + 3] == L';') {
                int k = i + 4; while (k < j && t[k] != L';') k++;
                free(LOGURL); LOGURL = NULL;
                if (k < j && j - k - 1 > 0) { LOGURL = malloc((j - k) * sizeof(wchar_t)); memcpy(LOGURL, t + k + 1, (j - k - 1) * sizeof(wchar_t)); LOGURL[j - k - 1] = 0; }
            }
            i = j >= n ? n : j + (t[j] == 7 ? 1 : 2);
        } else if (i + 1 < n && t[i + 1] == L'[') {   /* CSI: 색만 (38;2;r;g;b · 39) */
            int j = i + 2; while (j < n && !(t[j] >= 0x40 && t[j] <= 0x7e)) j++;
            if (j < n && t[j] == L'm') {
                int r, g, b;
                if (swscanf(t + i + 2, L"38;2;%d;%d;%d", &r, &g, &b) == 3) { LOGLC = RGB(r, g, b); LOGLCON = 1; }
                else if (j - i - 2 == 2 && t[i + 2] == L'3' && t[i + 3] == L'9') LOGLCON = 0;
                else if (j - i - 2 == 0 || (j - i - 2 == 1 && t[i + 2] == L'0')) { LOGLCON = 0; free(LOGURL); LOGURL = NULL; }   /* ESC[m · ESC[0m = 모두 되돌림 (ESC[4m 밑줄 등은 무시) */
            }
            i = j >= n ? n : j + 1;
        } else i++;
        st = i;
    }
    logPut(t + st, n - st, LOGCOL);
}
static COLORREF logKind(const wchar_t *t) {
    while (*t == L' ') t++;
    if (*t == L'✖') return CR_RED;
    if (*t == L'⚠') return CR_ORANGE;
    static const wchar_t *SYS[] = {L"▶", L"■", L"✔", L"⧉", L"🔑", L"🤖", L"🪟", L"🌐", L"[selftest]", L"  ", NULL};
    for (int i = 0; SYS[i]; i++) if (!wcsncmp(t, SYS[i], wcslen(SYS[i])) && i < 9) return CR_MINT;
    return CR_CODE;
}
static void logAppend(const wchar_t *t) {
    if ((EMUSHOT || MEMTEST) && SELFOUT[0]) {   /* --emushot · --memtest: 로그를 파일에도 바로 (CI 가 멈췄을 때 어디까지 갔는지 보려고) */
        wchar_t lp[MAX_PATH + 16]; _snwprintf(lp, MAX_PATH + 16, L"%ls.live.log", SELFOUT); lp[MAX_PATH + 15] = 0;
        HANDLE f = CreateFileW(lp, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) { int m = WideCharToMultiByte(CP_UTF8, 0, t, -1, NULL, 0, NULL, NULL); char *u = malloc(m + 1); if (u) { WideCharToMultiByte(CP_UTF8, 0, t, -1, u, m, NULL, NULL); DWORD wr; WriteFile(f, u, (DWORD)strlen(u), &wr, NULL); free(u); } CloseHandle(f); }
    }
    GETTEXTLENGTHEX gl0 = {GTL_NUMCHARS | GTL_PRECISE, 1200}; int n = (int)SendMessageW(hLog, EM_GETTEXTLENGTHEX, (WPARAM)&gl0, 0);   /* 글자 자리 (링크 범위와 같은 단위) */
    if (n > 200000) { SendMessageW(hLog, EM_SETSEL, 0, n / 2);   /* 40 만 → 20 만 글자 (memtest: 로그 6000 줄에 개인 메모리 +1.3 MB) */ SendMessageW(hLog, EM_REPLACESEL, FALSE, (LPARAM)L"");
        int k = 0; for (int i = 0; i < NLK; i++) { if (LKS[i].a < n / 2) { free(LKS[i].url); continue; } LKS[i].a -= n / 2; LKS[i].b -= n / 2; LKS[k++] = LKS[i]; } NLK = k; }
    static wchar_t *carry; wchar_t *joined = NULL;   /* 나뉘어 온 ESC 줄: 끝까지 온 뒤에 */
    if (carry) { size_t a = wcslen(carry), b = wcslen(t); joined = malloc((a + b + 1) * sizeof(wchar_t)); memcpy(joined, carry, a * sizeof(wchar_t)); memcpy(joined + a, t, (b + 1) * sizeof(wchar_t)); free(carry); carry = NULL; t = joined; }
    { const wchar_t *x = wcsrchr(t, 27);
      if (x) { int done = 0; if (x[1] == L'[') { for (const wchar_t *q = x + 2; *q; q++) if (*q >= 0x40 && *q <= 0x7e) { done = 1; break; } }
               else if (x[1] == L'\\') done = 1; else if (x[1] == L']') { for (const wchar_t *q = x + 2; *q; q++) if (*q == 7) { done = 1; break; } } else if (x[1]) done = 1;
               if (!done) { carry = _wcsdup(x); ((wchar_t *)x)[0] = 0; } } }
    while (*t) {
        const wchar_t *e = t; while (*e && *e != L'\r' && *e != L'\n') e++;
        if (LOGBOL && (e > t || *e)) {
            SYSTEMTIME st; GetLocalTime(&st); wchar_t ts[16]; _snwprintf(ts, 16, L"%02d:%02d:%02d  ", st.wHour, st.wMinute, st.wSecond); ts[15] = 0;
            logPut(ts, (int)wcslen(ts), CR_TS); LOGCOL = logKind(t); LOGBOL = 0;
        }
        logSeg(t, (int)(e - t));
        if (*e) { int k = (e[0] == L'\r' && e[1] == L'\n') ? 2 : 1; logPut(L"\r", 1, LOGCOL); LOGBOL = 1; e += k; }
        t = e;
    }
    free(joined);
    SendMessageW(hLog, WM_VSCROLL, SB_BOTTOM, 0);
}
static void logLine(const wchar_t *fmt, ...) { wchar_t b[2048]; va_list ap; va_start(ap, fmt); _vsnwprintf(b, 2046, fmt, ap); va_end(ap); b[2045] = 0; wcscat(b, L"\r\n"); logAppend(b); }
static const wchar_t *baseName(const wchar_t *p) { const wchar_t *s = wcsrchr(p, L'\\'); return s ? s + 1 : p; }
static void msgf(UINT icon, const wchar_t *fmt, const wchar_t *arg) { wchar_t m[MAX_PATH + 160]; _snwprintf(m, MAX_PATH + 160, fmt, arg); m[MAX_PATH + 159] = 0; if (SELFTEST) logLine(L"%ls", m); else MessageBoxW(hMain, m, L"JawBreaker Dev.", MB_OK | icon); }

/* ================= 파일 (UTF-8 ↔ 글자) ================= */
static char *readFileA(const wchar_t *p, DWORD *len) {
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    DWORD n = GetFileSize(f, NULL), got = 0; char *b = malloc(n + 1);
    if (!b || !ReadFile(f, b, n, &got, NULL)) { CloseHandle(f); free(b); return NULL; }
    CloseHandle(f); b[got] = 0; if (len) *len = got; return b;
}
static int writeFileA(const wchar_t *p, const char *b, DWORD n) {
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD w = 0; int ok = WriteFile(f, b, n, &w, NULL) && w == n; CloseHandle(f); return ok;
}
static int isTextName(const wchar_t *p) {
    const wchar_t *x = wcsrchr(p, L'.'); if (!x) return 0;
    static const wchar_t *E[] = {L".jb", L".jbl", L".jbx", L".jbs", L".json", L".txt", L".md", L".bat", L".cmd", L".tl", L".csv",
        L".js", L".mjs", L".cjs", L".ts", L".c", L".h", L".cpp", L".hpp", L".cc", L".cxx", L".hh", L".cs", L".py", L".php", L".html", L".css", L".xml", L".csproj", L".yml", L".yaml", L".ini", L".cfg", NULL};
    for (int i = 0; E[i]; i++) if (!_wcsicmp(x, E[i])) return 1;
    return 0;
}
/* UTF-8 → 코드 칸 글자 (줄 끝 \r\n) */
static wchar_t *utf8ToEdit(const char *b, int n) {
    int off = (n >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF) ? 3 : 0;
    int m = MultiByteToWideChar(CP_UTF8, 0, b + off, n - off, NULL, 0); wchar_t *w = malloc((m * 2 + 1) * sizeof(wchar_t)), *t = malloc((m + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, b + off, n - off, t, m); t[m] = 0;
    int o = 0; for (int i = 0; i < m; i++) { if (t[i] == L'\r') continue; if (t[i] == L'\n') w[o++] = L'\r'; w[o++] = t[i]; } w[o] = 0; free(t);
    return w;
}
/* 파일의 글자 방식: 0 UTF-8 · 1 UTF-8 (BOM) · 2 UTF-16 LE · 3 UTF-16 BE · 4 이 PC 의 옛 방식 (한국어 Windows = CP949) · 5 그 방식으로도 못 읽는 바이트가 있음 (바이트 하나 = 글자 하나) — 저장할 때 그대로 */
enum { EN_U8, EN_BOM, EN_16L, EN_16B, EN_ANSI, EN_RAW };
static UINT sysCp(void) {   /* Windows 의 옛 글자 방식 번호 (한국어 = 949) — 이 프로그램은 매니페스트로 UTF-8 이라 CP_ACP 는 늘 65001 */
    static UINT cp; if (cp) return cp;
    wchar_t v[16] = L""; DWORD n = sizeof v - sizeof(wchar_t); HKEY k;
    if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Nls\\CodePage", 0, KEY_READ, &k)) { RegQueryValueExW(k, L"ACP", NULL, NULL, (BYTE *)v, &n); RegCloseKey(k); }
    cp = (UINT)_wtoi(v);
    if (!cp || cp == CP_UTF8) { DWORD u = 0; if (GetLocaleInfoW(GetUserDefaultLCID(), LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER, (wchar_t *)&u, sizeof u / sizeof(wchar_t)) && u) cp = u; }
    if (!cp || !IsValidCodePage(cp)) cp = 1252;
    return cp;
}
static int ansiExact(const char *b, int n) {   /* 옛 방식으로 읽었다가 다시 써도 같은 바이트인지 (아니면 못 읽는 바이트가 ? 로 바뀌어 저장됨) */
    int m = MultiByteToWideChar(sysCp(), 0, b, n, NULL, 0); if (m <= 0) return 0;
    wchar_t *w = malloc(m * sizeof(wchar_t)); char *c = malloc(n + 1); MultiByteToWideChar(sysCp(), 0, b, n, w, m);
    int k = WideCharToMultiByte(sysCp(), 0, w, m, c, n, NULL, NULL), ok = k == n && !memcmp(b, c, n); free(w); free(c); return ok;
}
static int fileEnc(const unsigned char *b, DWORD n) {   /* -1 = 글자 파일이 아님 */
    if (n >= 2 && b[0] == 0xFF && b[1] == 0xFE) return EN_16L;
    if (n >= 2 && b[0] == 0xFE && b[1] == 0xFF) return EN_16B;
    DWORD m = n < 1u << 20 ? n : 1u << 20, odd = 0;
    for (DWORD i = 0; i < m; i++) { if (!b[i]) return -1; if (b[i] < 32 && b[i] != '\n' && b[i] != '\r' && b[i] != '\t' && b[i] != 12 && b[i] != 27) odd++; }
    if (odd > m / 20) return -1;
    if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) return EN_BOM;
    return !n || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)b, (int)n, NULL, 0) > 0 ? EN_U8 : ansiExact((const char *)b, (int)n) ? EN_ANSI : EN_RAW;
}
static wchar_t *crlfW(wchar_t *t, int m) {   /* 줄 끝을 코드 칸의 \r\n 으로 · t 는 여기서 놓음 */
    wchar_t *w = malloc((m * 2 + 1) * sizeof(wchar_t)); int o = 0;
    for (int i = 0; i < m; i++) { if (t[i] == L'\r') continue; if (t[i] == L'\n') w[o++] = L'\r'; w[o++] = t[i]; }
    w[o] = 0; free(t); return w;
}
static wchar_t *fileToEdit(const char *b, DWORD n, int enc) {
    if (enc == EN_U8 || enc == EN_BOM) return utf8ToEdit(b, (int)n);
    int m; wchar_t *t;
    if (enc == EN_ANSI) { m = MultiByteToWideChar(sysCp(), 0, b, (int)n, NULL, 0); t = malloc((m + 1) * sizeof(wchar_t)); MultiByteToWideChar(sysCp(), 0, b, (int)n, t, m); }
    else if (enc == EN_RAW) { m = (int)n; t = malloc((m + 1) * sizeof(wchar_t)); for (int i = 0; i < m; i++) t[i] = (unsigned char)b[i]; }
    else { m = (int)(n / 2) - 1; if (m < 0) m = 0; t = malloc((m + 1) * sizeof(wchar_t)); for (int i = 0; i < m; i++) { unsigned char x = (unsigned char)b[2 + 2 * i], y = (unsigned char)b[3 + 2 * i]; t[i] = (wchar_t)(enc == EN_16L ? x | y << 8 : y | x << 8); } }
    return crlfW(t, m);
}
static int fileCrlf(const char *b, DWORD n, int enc) {   /* 첫 줄의 끝이 \r\n 인지 */
    int st = enc == EN_16L || enc == EN_16B ? 2 : 1, lo = enc == EN_16B ? 1 : 0;
    for (DWORD i = lo; i < n; i += st) if (b[i] == '\n' && (st == 1 || !b[lo ? i - 1 : i + 1])) return i >= (DWORD)(st + lo) && b[i - st] == '\r';
    return 0;
}
/* 글자 → UTF-8 (줄 끝 \n) */
static char *wideToUtf8(const wchar_t *src, DWORD *n) {
    size_t L = wcslen(src); wchar_t *w = malloc((L + 1) * sizeof(wchar_t)); int o = 0;
    for (size_t i = 0; i < L; i++) { if (src[i] == L'\r') { w[o++] = L'\n'; if (src[i + 1] == L'\n') i++; } else w[o++] = src[i]; } w[o] = 0;
    int m = WideCharToMultiByte(CP_UTF8, 0, w, o, NULL, 0, NULL, NULL); char *b = malloc(m + 1);
    WideCharToMultiByte(CP_UTF8, 0, w, o, b, m, NULL, NULL); b[m] = 0; free(w); *n = (DWORD)m; return b;
}
static wchar_t *editText(void) { int L = GetWindowTextLengthW(hEdit); wchar_t *w = malloc((L + 1) * sizeof(wchar_t)); GetWindowTextW(hEdit, w, L + 1); return w; }

/* ================= 색칠 (주석 · 문자열 · 키워드 · 형식 · 숫자) ================= */
static const wchar_t *KW[] = {L"Use", L"use", L"Lib", L"call", L"var", L"public", L"private", L"if", L"else", L"loop", L"while", L"run", L"func", L"true", L"false", L"as", L"obj", L"cam", L"spk", L"to", L"for", L"parent", L"id", L"Type", NULL};
static const wchar_t *TY[] = {L"int", L"float", L"double", L"string", L"bit", L"matrix", L"list", L"compound", L"data", NULL};
enum { C_TEXT, C_KW, C_TYPE, C_STR, C_NUM, C_COM, C_JKEY, C_JSTR, C_JNUM, C_JLIT, C_BR1, C_BR2, C_BR3, C_N };
/* 웹 판 #hl 의 색: 키워드 분홍 (굵게) · 형식 민트 · 문자열 노랑 · 숫자 보라 · 주석 흐린 보라 (기울임) */
/* JSON (VS Code 처럼): 키 하늘색 · 문자열 값 주황 · 숫자 연두 · true/false/null 파랑 · 괄호는 깊이마다 금색 · 자주 · 파랑 (밝은 테마는 진한 색) */
static int synLight(void) { return GetRValue(SY.code) + GetGValue(SY.code) + GetBValue(SY.code) < 384; }
static COLORREF jsonCol(int c) {
    static const COLORREF D[7] = {RGB(156, 220, 254), RGB(206, 145, 120), RGB(181, 206, 168), RGB(86, 156, 214), RGB(255, 215, 0), RGB(218, 112, 214), RGB(23, 159, 255)};
    static const COLORREF Lt[7] = {RGB(4, 81, 165), RGB(163, 21, 21), RGB(9, 134, 88), RGB(0, 0, 255), RGB(4, 49, 250), RGB(49, 147, 49), RGB(123, 56, 20)};
    return (synLight() ? Lt : D)[c - C_JKEY];
}
static COLORREF colOf(int c) { if (c >= C_JKEY && c <= C_BR3) return jsonCol(c); return c == C_KW ? CR_PINK : c == C_TYPE ? CR_MINT : c == C_STR ? CR_YELLOW : c == C_NUM ? CR_VIOLET : c == C_COM ? CR_COM : CR_CODE; }
static int inList(const wchar_t *w, int n, const wchar_t **L) { for (int i = 0; L[i]; i++) if ((int)wcslen(L[i]) == n && !wcsncmp(L[i], w, n)) return 1; return 0; }
static void paintRange(int a, int b, int c) {
    CHARFORMAT2W cf; ZeroMemory(&cf, sizeof cf); cf.cbSize = sizeof cf; cf.dwMask = CFM_COLOR | CFM_ITALIC | CFM_BOLD; cf.crTextColor = colOf(c); cf.dwEffects = (c == C_COM ? CFE_ITALIC : 0) | (c == C_KW ? CFE_BOLD : 0);
    CHARRANGE cr = {a, b}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr); SendMessageW(hEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
}
static wchar_t *editTextRE(int *len) {   /* RichEdit 위치와 같은 글자 (\r 하나가 한 칸) */
    int L = GetWindowTextLengthW(hEdit); wchar_t *w = malloc((L + 1) * sizeof(wchar_t)); GETTEXTEX gt = {(DWORD)((L + 1) * sizeof(wchar_t)), GT_DEFAULT, 1200, NULL, NULL};
    L = (int)SendMessageW(hEdit, EM_GETTEXTEX, (WPARAM)&gt, (LPARAM)w); w[L] = 0; *len = L; return w;
}
/* ---- 다른 언어 (js · Node · C · C++ · C# · Python · 배치 · JSON) 의 색칠: 같은 색 (키워드 분홍 · 형식 민트 · 문자열 노랑 · 숫자 보라 · 주석) ----
 *   여러 줄 주석 (슬래시 별 … 별 슬래시) 만 줄을 넘음 → 칠할 범위 앞의 글자를 훑어 시작 상태를 앎 (blockBefore) · 그 밖 (문자열 · 파이썬 세 따옴표) 은 줄 안에서 */
enum { LG_JB, LG_C, LG_CPP, LG_CS, LG_JS, LG_PY, LG_BAT, LG_JSON, LG_PLAIN, LG_MD };
static int extIs(const wchar_t *p, const wchar_t *list);
static int langOf(const wchar_t *p) {
    if (extIs(p, L".jb.jbl.jbs")) return LG_JB;
    if (extIs(p, L".c.h")) return LG_C;
    if (extIs(p, L".cpp.hpp.cc.cxx.hh")) return LG_CPP;
    if (extIs(p, L".cs")) return LG_CS;
    if (extIs(p, L".js.mjs.cjs.ts.php")) return LG_JS;   /* PHP 도 JS 색칠 (// 와 블록 주석 · 문자열 · 거의 같은 키워드) */
    if (extIs(p, L".py")) return LG_PY;
    if (extIs(p, L".bat.cmd")) return LG_BAT;
    if (extIs(p, L".json.csproj")) return LG_JSON;
    if (extIs(p, L".md.jbx")) return LG_MD;   /* .jbx = 사용자 라이브러리 설명서 (마크다운으로 보여 줌 · jbxDocA) */
    return p[0] ? LG_PLAIN : LG_JB;   /* 그 밖 = 색 없이 */
}
static const wchar_t *KW_C[] = {L"if", L"else", L"for", L"while", L"do", L"switch", L"case", L"default", L"break", L"continue", L"return", L"goto", L"sizeof", L"typedef", L"struct", L"union", L"enum", L"static", L"extern", L"const", L"volatile", L"inline", L"register", L"restrict", L"NULL", L"true", L"false", NULL};
static const wchar_t *KW_CPP[] = {L"class", L"namespace", L"template", L"typename", L"public", L"private", L"protected", L"virtual", L"override", L"new", L"delete", L"this", L"try", L"catch", L"throw", L"using", L"nullptr", L"operator", L"friend", L"constexpr", L"noexcept", L"explicit", L"mutable", L"static_cast", L"reinterpret_cast", L"const_cast", L"dynamic_cast", L"final", NULL};
static const wchar_t *KW_CS[] = {L"if", L"else", L"for", L"foreach", L"in", L"while", L"do", L"switch", L"case", L"default", L"break", L"continue", L"return", L"goto", L"class", L"struct", L"interface", L"enum", L"namespace", L"using", L"public", L"private", L"protected", L"internal", L"static", L"readonly", L"const", L"new", L"this", L"base", L"try", L"catch", L"finally", L"throw", L"null", L"true", L"false", L"async", L"await", L"var", L"override", L"virtual", L"abstract", L"sealed", L"partial", L"out", L"ref", L"params", L"is", L"as", L"typeof", L"unsafe", L"fixed", L"lock", L"get", L"set", L"record", NULL};
static const wchar_t *KW_JS[] = {L"if", L"else", L"for", L"of", L"in", L"while", L"do", L"switch", L"case", L"default", L"break", L"continue", L"return", L"function", L"class", L"extends", L"new", L"this", L"super", L"const", L"let", L"var", L"try", L"catch", L"finally", L"throw", L"typeof", L"instanceof", L"delete", L"void", L"yield", L"async", L"await", L"import", L"export", L"from", L"require", L"module", L"exports", L"null", L"undefined", L"true", L"false", L"static", L"get", L"set", NULL};
static const wchar_t *KW_PY[] = {L"if", L"elif", L"else", L"for", L"while", L"in", L"not", L"and", L"or", L"is", L"def", L"class", L"return", L"yield", L"import", L"from", L"as", L"with", L"try", L"except", L"finally", L"raise", L"pass", L"break", L"continue", L"lambda", L"global", L"nonlocal", L"assert", L"del", L"async", L"await", L"None", L"True", L"False", L"self", NULL};
static const wchar_t *KW_BAT[] = {L"echo", L"set", L"if", L"else", L"goto", L"call", L"exit", L"for", L"in", L"do", L"not", L"exist", L"errorlevel", L"defined", L"cd", L"pause", L"where", L"chcp", L"setlocal", L"endlocal", L"start", L"shift", L"off", L"on", L"nul", NULL};
static const wchar_t *KW_JSON[] = {L"true", L"false", L"null", NULL};
static const wchar_t *TY_C[] = {L"int", L"char", L"short", L"long", L"float", L"double", L"void", L"unsigned", L"signed", L"bool", L"size_t", L"int8_t", L"int16_t", L"int32_t", L"int64_t", L"uint8_t", L"uint16_t", L"uint32_t", L"uint64_t", L"wchar_t", L"FILE", L"auto", L"string", L"vector", L"map", L"std", NULL};
static const wchar_t *TY_CS[] = {L"int", L"long", L"short", L"byte", L"sbyte", L"uint", L"ulong", L"ushort", L"float", L"double", L"decimal", L"bool", L"char", L"string", L"object", L"void", L"dynamic", L"nint", L"List", L"Dictionary", L"Task", NULL};
static const wchar_t *TY_JS[] = {L"Array", L"Object", L"String", L"Number", L"Boolean", L"Map", L"Set", L"Promise", L"JSON", L"Math", L"console", L"process", L"Buffer", L"Date", L"Error", NULL};
static const wchar_t *TY_PY[] = {L"int", L"float", L"str", L"bool", L"list", L"dict", L"tuple", L"set", L"bytes", L"object", L"print", L"len", L"range", L"open", NULL};
static int inListI(const wchar_t *w, int n, const wchar_t **L) { for (int i = 0; L[i]; i++) if ((int)wcslen(L[i]) == n && !_wcsnicmp(L[i], w, n)) return 1; return 0; }
static int lgBlock(int lg) { return lg == LG_C || lg == LG_CPP || lg == LG_CS || lg == LG_JS; }
/* 문자 위치 ca 앞에서 여러 줄 주석 안인지 (그 앞 글자를 모두 훑음 · 문자열 · // 주석 안의 여는 표시는 셈하지 않음) */
static int blockBefore(LONG ca, int lg) {
    if (!lgBlock(lg) || ca <= 0) return 0;
    wchar_t *w = malloc((ca + 2) * sizeof(wchar_t)); TEXTRANGEW tr = {{0, ca}, w};
    int L = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr), in = 0; w[L] = 0;
    for (int i = 0; i < L; i++) {
        wchar_t c = w[i];
        if (in) { if (c == L'*' && w[i + 1] == L'/') { in = 0; i++; } continue; }
        if (c == L'/' && w[i + 1] == L'*') { in = 1; i++; continue; }
        if (c == L'/' && w[i + 1] == L'/') { while (i < L && w[i] != L'\r' && w[i] != L'\n') i++; continue; }
        if (c == L'"' || c == L'\'' || (c == L'`' && lg == LG_JS)) { wchar_t q = c; i++; while (i < L && w[i] != q && w[i] != L'\r' && w[i] != L'\n') { if (w[i] == L'\\') i++; i++; } }
    }
    free(w); return in;
}
/* 줄들 w[0..L) (ca 부터) 을 lg 규칙으로 칠함 — PAINT(시작, 끝, 색) */
#define CPAINT(x, y, c) paintFn(ca + (x), ca + (y), (c))
/* 마크다운 (.md · .jbx 설명서): 줄마다 — # 제목 = 분홍 · ``` 울타리 · > 인용 = 주석색 · 목록 표시 = 보라 · `코드` = 노랑 · **굵게** = 민트 (울타리 안 여러 줄은 색 없이 · 줄 안에서 끝남) */
static void mdColor(const wchar_t *w, int L, LONG ca, void (*paintFn)(long, long, int)) {
    for (int i = 0; i < L;) {
        int e = i; while (e < L && w[e] != L'\r' && w[e] != L'\n') e++;
        int b = i; while (b < e && (w[b] == L' ' || w[b] == L'\t')) b++;
        if (b < e && w[b] == L'#') CPAINT(b, e, C_KW);
        else if (b + 2 < e + 1 && e - b >= 3 && w[b] == L'`' && w[b + 1] == L'`' && w[b + 2] == L'`') CPAINT(b, e, C_COM);
        else if (b < e && w[b] == L'>') CPAINT(b, e, C_COM);
        else {
            int k = b;
            if (k + 1 < e && (w[k] == L'-' || w[k] == L'*' || w[k] == L'+') && w[k + 1] == L' ') CPAINT(k, k + 1, C_NUM);
            else { int d = k; while (d < e && iswdigit(w[d])) d++; if (d > k && d + 1 < e && w[d] == L'.' && w[d + 1] == L' ') CPAINT(k, d + 1, C_NUM); }
            for (int j = b; j < e; j++) {
                if (w[j] == L'`') { int q = j + 1; while (q < e && w[q] != L'`') q++; if (q < e) { CPAINT(j, q + 1, C_STR); j = q; } }
                else if (w[j] == L'*' && j + 1 < e && w[j + 1] == L'*') { int q = j + 2; while (q + 1 < e && !(w[q] == L'*' && w[q + 1] == L'*')) q++; if (q + 1 < e) { CPAINT(j, q + 2, C_TYPE); j = q + 1; } }
            }
        }
        i = e; while (i < L && (w[i] == L'\r' || w[i] == L'\n')) i++;
    }
}
static void codeColor(const wchar_t *w, int L, LONG ca, int lg, int inB, void (*paintFn)(long, long, int)) {
    const wchar_t **kw = lg == LG_C ? KW_C : lg == LG_CPP ? KW_CPP : lg == LG_CS ? KW_CS : lg == LG_JS ? KW_JS : lg == LG_PY ? KW_PY : lg == LG_BAT ? KW_BAT : KW_JSON;
    const wchar_t **ty = lg == LG_C || lg == LG_CPP ? TY_C : lg == LG_CS ? TY_CS : lg == LG_JS ? TY_JS : lg == LG_PY ? TY_PY : NULL;
    int bol = 1;   /* 줄 첫머리 (빈칸만 지남) */
    for (int i = 0; i < L;) {
        wchar_t c = w[i];
        if (c == L'\r' || c == L'\n') { bol = 1; i++; continue; }
        if (inB) { int j = i; while (j < L && !(w[j] == L'*' && j + 1 < L && w[j + 1] == L'/')) j++; if (j < L) { j += 2; inB = 0; } CPAINT(i, j, C_COM); i = j; bol = 0; continue; }
        if (c == L' ' || c == L'\t') { i++; continue; }
        int lineCom = (lgBlock(lg) && c == L'/' && i + 1 < L && w[i + 1] == L'/') || (lg == LG_PY && c == L'#')
            || (lg == LG_BAT && bol && ((c == L':' && i + 1 < L && w[i + 1] == L':') || ((c == L'r' || c == L'R') && i + 3 <= L && !_wcsnicmp(w + i, L"rem", 3) && (i + 3 == L || w[i + 3] == L' ' || w[i + 3] == L'\r' || w[i + 3] == L'\n'))));
        if (lineCom) { int j = i; while (j < L && w[j] != L'\r' && w[j] != L'\n') j++; CPAINT(i, j, C_COM); i = j; continue; }
        if (lgBlock(lg) && c == L'/' && i + 1 < L && w[i + 1] == L'*') { inB = 1; int j = i + 2; while (j < L && !(w[j] == L'*' && j + 1 < L && w[j + 1] == L'/')) j++; if (j < L) { j += 2; inB = 0; } CPAINT(i, j, C_COM); i = j; bol = 0; continue; }
        if ((lg == LG_C || lg == LG_CPP || lg == LG_CS) && bol && c == L'#') {   /* #include <x.h> · #define … */
            int j = i + 1; while (j < L && (w[j] == L' ' || w[j] == L'\t')) j++; while (j < L && iswalpha(w[j])) j++;
            CPAINT(i, j, C_KW);
            int k = j; while (k < L && (w[k] == L' ' || w[k] == L'\t')) k++;
            if (k < L && w[k] == L'<') { int e = k; while (e < L && w[e] != L'>' && w[e] != L'\r' && w[e] != L'\n') e++; if (e < L && w[e] == L'>') e++; CPAINT(k, e, C_STR); j = e; }
            i = j; bol = 0; continue;
        }
        bol = 0;
        if (c == L'"' || (c == L'\'' && lg != LG_BAT && lg != LG_JSON) || (c == L'`' && lg == LG_JS)) {
            int j = i + 1;
            if (lg == LG_PY && i + 2 < L && w[i + 1] == c && w[i + 2] == c) {   /* 세 따옴표 (줄 안에서만) */
                j = i + 3; while (j < L && !(w[j] == c && j + 2 < L && w[j + 1] == c && w[j + 2] == c) && w[j] != L'\r' && w[j] != L'\n') j++;
                if (j + 2 < L && w[j] == c) j += 3;
            } else { while (j < L && w[j] != c && w[j] != L'\r' && w[j] != L'\n') { if (w[j] == L'\\' && lg != LG_BAT && j + 1 < L) j++; j++; } if (j < L && w[j] == c) j++; }
            CPAINT(i, j, C_STR); i = j; continue;
        }
        if (lg == LG_BAT && c == L'%') {   /* %이름% · %~dp0 · %1 */
            int j = i + 1; if (j < L && w[j] == L'~') { while (j < L && iswalnum(w[j])) j++; } else if (j < L && iswdigit(w[j])) j++; else { while (j < L && w[j] != L'%' && w[j] != L'\r' && w[j] != L'\n' && w[j] != L' ') j++; if (j < L && w[j] == L'%') j++; }
            CPAINT(i, j, C_NUM); i = j; continue;
        }
        if (lg == LG_BAT && c == L':' && (i == 0 || w[i - 1] == L'\n' || w[i - 1] == L'\r')) { int j = i; while (j < L && w[j] != L'\r' && w[j] != L'\n' && w[j] != L' ') j++; CPAINT(i, j, C_KW); i = j; continue; }   /* 이름표 */
        if ((c >= L'0' && c <= L'9') && (i == 0 || !(iswalnum(w[i - 1]) || w[i - 1] == L'_'))) { int j = i; while (j < L && (iswalnum(w[j]) || w[j] == L'.' || w[j] == L'_')) j++; CPAINT(i, j, C_NUM); i = j; continue; }
        if (iswalpha(c) || c == L'_' || (c == L'@' && lg == LG_BAT)) {
            int j = i + (c == L'@'); while (j < L && (iswalnum(w[j]) || w[j] == L'_')) j++;
            int a = i + (c == L'@');
            if (lg == LG_BAT ? inListI(w + a, j - a, kw) : inList(w + a, j - a, kw)) CPAINT(i, j, C_KW); else if (ty && inList(w + a, j - a, ty)) CPAINT(i, j, C_TYPE);
            i = j; continue;
        }
        i++;
    }
}
static void jsonColor(const wchar_t *w, int L, LONG ca, int depth, void (*paintFn)(long, long, int)) {
    for (int i = 0; i < L;) {
        wchar_t c = w[i];
        if (c == L'"') {
            int j = i + 1; while (j < L && w[j] != L'"' && w[j] != L'\r' && w[j] != L'\n') { if (w[j] == L'\\' && j + 1 < L) j++; j++; } if (j < L && w[j] == L'"') j++;
            int k = j; while (k < L && (w[k] == L' ' || w[k] == L'\t')) k++;
            CPAINT(i, j, k < L && w[k] == L':' ? C_JKEY : C_JSTR); i = j; continue;
        }
        if (c == L'/' && i + 1 < L && w[i + 1] == L'/') { int j = i; while (j < L && w[j] != L'\r' && w[j] != L'\n') j++; CPAINT(i, j, C_COM); i = j; continue; }   /* jsonc */
        if (c == L'{' || c == L'[') { CPAINT(i, i + 1, C_BR1 + depth % 3); depth++; i++; continue; }
        if (c == L'}' || c == L']') { if (depth > 0) depth--; CPAINT(i, i + 1, C_BR1 + depth % 3); i++; continue; }
        if ((c >= L'0' && c <= L'9') || (c == L'-' && i + 1 < L && w[i + 1] >= L'0' && w[i + 1] <= L'9')) {
            int j = i + 1; while (j < L && (iswalnum(w[j]) || w[j] == L'.' || ((w[j] == L'+' || w[j] == L'-') && (w[j - 1] == L'e' || w[j - 1] == L'E')))) j++;
            CPAINT(i, j, C_JNUM); i = j; continue;
        }
        if (iswalpha(c)) { int j = i; while (j < L && iswalnum(w[j])) j++; if (inList(w + i, j - i, KW_JSON)) CPAINT(i, j, C_JLIT); i = j; continue; }
        i++;
    }
}
/* JB (.jb · .jbl): 주석 · 문자열 (%이름% · 이스케이프) · 링크 · 숫자 · 키워드 · 형식 */
static void jbColor(const wchar_t *w, int L, LONG ca, void (*paintFn)(long, long, int)) {
    for (int i = 0; i < L;) {
        wchar_t c = w[i];
        if (c == L'/' && i + 1 < L && w[i + 1] == L'/') { int j = i; while (j < L && w[j] != L'\r' && w[j] != L'\n') j++; CPAINT(i, j, C_COM); i = j; continue; }
        if (c == L'"') { int j = i + 1; while (j < L && w[j] != L'"' && w[j] != L'\r' && w[j] != L'\n') { if (w[j] == L'\\' && j + 1 < L) j++; j++; } if (j < L && w[j] == L'"') j++; CPAINT(i, j, C_STR);
            for (int k = i + 1; k < j - 1; k++) {   /* "…%이름%…" 의 %이름% · %별칭.변수% 를 강조 (웹 판 Lite 와 같게 · %% = % 글자라 건너뜀) · \n \t \" \\ 같은 이스케이프는 민트 */
                if (w[k] == L'\\' && k + 1 < j) { CPAINT(k, k + 2, C_TYPE); k++; continue; }
                if (w[k] != L'%') continue; if (w[k + 1] == L'%') { k++; continue; }
                int q = k + 1, dots = 0; if (!(iswalpha(w[q]) || w[q] == L'_' || w[q] > 0x7f)) continue;
                while (q < j && (iswalnum(w[q]) || w[q] == L'_' || w[q] > 0x7f || (w[q] == L'.' && !dots && q + 1 < j && (iswalpha(w[q + 1]) || w[q + 1] == L'_' || w[q + 1] > 0x7f)))) { if (w[q] == L'.') dots++; q++; }
                if (q < j && w[q] == L'%') { CPAINT(k, q + 1, C_KW); k = q; } }
            i = j; continue; }
        if (c == L'[' && i + 1 < L && w[i + 1] == L'[') {   /* 링크 [[주소|색]] (웹 판 urlish 와 거의 같게: 빈칸 · 따옴표 · 쉼표 · 대괄호 없음 + . 또는 :) */
            int j = i + 2, dot = 0; while (j + 1 < L && !(w[j] == L']' && w[j + 1] == L']') && w[j] > L' ' && w[j] != L'"' && w[j] != L',' && w[j] != L'[' && w[j] != L']') { if (w[j] == L'.' || w[j] == L':') dot = 1; j++; }
            if (dot && j + 1 < L && w[j] == L']' && w[j + 1] == L']') { CPAINT(i, j + 2, C_STR); i = j + 2; continue; }
        }
        if ((c >= L'0' && c <= L'9') && (i == 0 || !(iswalnum(w[i - 1]) || w[i - 1] == L'_'))) { int j = i; while (j < L && (iswalnum(w[j]) || w[j] == L'.')) j++; CPAINT(i, j, C_NUM); i = j; continue; }
        if (iswalpha(c) || c == L'_') {
            int j = i; while (j < L && (iswalnum(w[j]) || w[j] == L'_')) j++;
            if (inList(w + i, j - i, KW)) CPAINT(i, j, C_KW); else if (inList(w + i, j - i, TY)) CPAINT(i, j, C_TYPE);
            i = j; continue;
        }
        i++;
    }
}
#undef CPAINT
/* 줄 끝의 상태 (다음 줄 시작 상태): 여러 줄 주석 언어 = 주석 안인지 · JSON = 괄호 깊이 · 그 밖 0 */
static int lineState(const wchar_t *w, int L, int lg, int st) {
    if (lg == LG_JSON) {
        for (int i = 0; i < L; i++) {
            wchar_t c = w[i];
            if (c == L'"') { i++; while (i < L && w[i] != L'"' && w[i] != L'\r' && w[i] != L'\n') { if (w[i] == L'\\') i++; i++; } }
            else if (c == L'/' && i + 1 < L && w[i + 1] == L'/') break;
            else if (c == L'{' || c == L'[') st++;
            else if ((c == L'}' || c == L']') && st > 0) st--;
        }
        return st;
    }
    if (!lgBlock(lg)) return 0;
    for (int i = 0; i < L; i++) {
        wchar_t c = w[i];
        if (st) { if (c == L'*' && i + 1 < L && w[i + 1] == L'/') { st = 0; i++; } continue; }
        if (c == L'/' && i + 1 < L && w[i + 1] == L'*') { st = 1; i++; continue; }
        if (c == L'/' && i + 1 < L && w[i + 1] == L'/') break;
        if (c == L'"' || c == L'\'' || (c == L'`' && lg == LG_JS)) { wchar_t q = c; i++; while (i < L && w[i] != q && w[i] != L'\r' && w[i] != L'\n') { if (w[i] == L'\\') i++; i++; } }
    }
    return st;
}
static int jsonDepthBefore(LONG ca) {
    if (ca <= 0) return 0;
    wchar_t *w = malloc((ca + 2) * sizeof(wchar_t)); if (!w) return 0; TEXTRANGEW tr = {{0, ca}, w};
    int L = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr); w[L] = 0;
    int d = lineState(w, L, LG_JSON, 0); free(w); return d;
}
/* 줄마다 칠한 내용 (글자 + 시작 상태) 의 지문 — 같으면 다시 칠하지 않음 (칠할 때마다 화면 전체가 다시 그려져 글자가 깜빡이던 것)
 *   고칠 때 (EN_CHANGE) 커서 줄 둘레를 지우고 · 줄 수가 바뀌면 그 뒤 줄 지문을 함께 밀어 둠 · 파일 · 테마 · 글꼴이 바뀌면 (recolor) 모두 지움 */
static unsigned *LKEY; static int LKN, LKLINES = -1;
static void lkReset(void) { if (LKEY) memset(LKEY, 0, LKN * sizeof *LKEY); LKLINES = -1; }
static void lkEnsure(int n) { if (n <= LKN) return; int m = n + 256; unsigned *p = realloc(LKEY, m * sizeof *p); if (!p) return; memset(p + LKN, 0, (m - LKN) * sizeof *p); LKEY = p; LKN = m; }
static void lkEdit(void) {
    if (!hEdit) return;
    int n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0); CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    int c = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax), d = LKLINES >= 0 ? n - LKLINES : 0, ad = d < 0 ? -d : d;
    lkEnsure(n + ad + 2); if (!LKEY || c < 0) { LKLINES = n; return; }
    if (d > 0) { for (int i = LKN - 1; i > c; i--) LKEY[i] = i - d >= 0 ? LKEY[i - d] : 0; }
    else if (d < 0) { for (int i = c + 1; i < LKN; i++) LKEY[i] = i - d < LKN ? LKEY[i - d] : 0; }
    for (int i = c - ad - 1; i <= c + 1; i++) if (i >= 0 && i < LKN) LKEY[i] = 0;
    LKLINES = n;
}
/* 색칠은 줄 안에서 끝남 (주석 · 문자열이 줄을 넘지 않음) → 아무 줄 범위나 따로 칠해도 결과가 같음
 *   고친 뒤: 보이는 줄 (+ 커서 줄) 만 바로 · 나머지는 TIMER_BGCOLOR 로 조금씩 (긴 파일에서 멈추지 않게)
 *   TOM (ITextDocument) 범위로 칠함 — 선택 · 스크롤을 건드리지 않고 · 되돌리기 기록에 남기지 않고 (tomSuspend) · Freeze 로 다시 그리기를 한 번만 */
static ITextDocument *TDOC;
static int BGLINE = -1, COMPOSING;   /* 다음에 칠할 화면 밖 줄 (-1 = 끝남) · 한글 등 조합 중 */
/* 이름 (run call) 이 없는 최상위 run 줄 끝에 그 run 의 자동 id 를 흐리게 — 실행기 rt_run_id 와 같은 값 (프로젝트 기준 경로 + 그 파일의 몇 번째 run · FNV-1a 64)
 *   최상위 run = 줄 맨 앞 (들여쓰기 없음) 의 run · 고칠 때마다 (ver) 다시 셈 */
static int RIDDOC = -1, RIDVER = -1, NRID; static int RIDLN[512]; static wchar_t RIDTX[512][24];
static void ridCompute(void) {
    if (CURD < 0) { NRID = 0; return; }
    if (RIDDOC == CURD && RIDVER == DOCS[CURD].ver) return;
    RIDDOC = CURD; RIDVER = DOCS[CURD].ver; NRID = 0;
    const wchar_t *p = DOCS[CURD].path; size_t pl = wcslen(PROJ);
    if (DOCS[CURD].kind || !extIs(p, L".jb") || !pl || _wcsnicmp(p, PROJ, pl) || (p[pl] != L'\\' && p[pl] != L'/')) return;
    char rel[MAX_PATH * 3]; WideCharToMultiByte(CP_UTF8, 0, p + pl + 1, -1, rel, sizeof rel, NULL, NULL); rel[sizeof rel - 1] = 0;
    int n = GetWindowTextLengthW(hEdit); wchar_t *w = malloc((n + 1) * sizeof(wchar_t)); if (!w) return; GetWindowTextW(hEdit, w, n + 1);
    int line = 0, k = 0;
    for (wchar_t *q = w; *q; ) {
        wchar_t *e = q; while (*e && *e != L'\r' && *e != L'\n') e++;
        if (e - q >= 3 && !wcsncmp(q, L"run", 3) && !(iswalnum(q[3]) || q[3] == L'_')) {
            int named = 0; for (wchar_t *z = q + 3; z < e && *z != L'{'; z++) if (!wcsncmp(z, L"call", 4) && (z == q + 3 || !iswalnum(z[-1])) && !iswalnum(z[4])) { named = 1; break; }
            if (!named && NRID < 512) {
                unsigned long long hsh = 0xcbf29ce484222325ULL;
                for (const unsigned char *c = (const unsigned char *)rel; *c; c++) { hsh ^= *c == '\\' ? '/' : *c; hsh *= 0x100000001b3ULL; }
                char ks[24]; snprintf(ks, sizeof ks, "#%d", k); for (const unsigned char *c = (const unsigned char *)ks; *c; c++) { hsh ^= *c; hsh *= 0x100000001b3ULL; }
                RIDLN[NRID] = line; _snwprintf(RIDTX[NRID], 24, L"%04llx-%04llx-%04llx-%04llx", (hsh >> 48) & 0xffff, (hsh >> 32) & 0xffff, (hsh >> 16) & 0xffff, hsh & 0xffff); RIDTX[NRID][23] = 0; NRID++;
            }
            k++;
        }
        if (*e == L'\r' && e[1] == L'\n') e++;
        q = *e ? e + 1 : e; line++;
    }
    free(w);
}
static void ridPaint(HWND h) {
    ridCompute(); if (!NRID) return;
    RECT rc; GetClientRect(h, &rc); int first = (int)SendMessageW(h, EM_GETFIRSTVISIBLELINE, 0, 0), lh = SC(22 * ZOOM / 100);
    HDC dc = GetDC(h); if (!dc) return;
    for (int i = 0; i < NRID; i++) {
        if (RIDLN[i] < first) continue;
        int ci = (int)SendMessageW(h, EM_LINEINDEX, RIDLN[i], 0); if (ci < 0) continue;
        int len = (int)SendMessageW(h, EM_LINELENGTH, ci, 0);
        POINTL pt; SendMessageW(h, EM_POSFROMCHAR, (WPARAM)&pt, ci + len); if (pt.y > rc.bottom) break;
        if (len > 0) { POINTL p0; SendMessageW(h, EM_POSFROMCHAR, (WPARAM)&p0, ci + len - 1); if (pt.x <= p0.x) pt.x = p0.x + SC(8); }
        textAt(dc, hFontCode, mix(TH.bg, TH.text, 70), pt.x + SC(18), pt.y, rc.right - pt.x - SC(18), lh, RIDTX[i], DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    ReleaseDC(h, dc);
}
static LRESULT CALLBACK editSub(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref) {   /* 한글 등 조합 중에는 색칠하지 않음 */
    (void)id; (void)ref;
    if (msg == WM_IME_STARTCOMPOSITION) COMPOSING = 1;
    else if (msg == WM_IME_ENDCOMPOSITION) COMPOSING = 0;
    if (msg == WM_PAINT) { LRESULT r = DefSubclassProc(h, msg, wp, lp); ridPaint(h); return r; }   /* run 의 자동 id */
    return DefSubclassProc(h, msg, wp, lp);
}
static void tomInit(void) {
    SetWindowSubclass(hEdit, editSub, 1, 0);
    IRichEditOle *ole = NULL;
    static const GUID IID_TDoc = {0x8CC497C0, 0xA1DF, 0x11CE, {0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D}};
    if (SendMessageW(hEdit, EM_GETOLEINTERFACE, 0, (LPARAM)&ole) && ole) { ole->lpVtbl->QueryInterface(ole, &IID_TDoc, (void **)&TDOC); ole->lpVtbl->Release(ole); }
}
static void tomPaint(long a, long b, int c) {
    ITextRange *r = NULL; ITextFont *f = NULL;
    if (FAILED(TDOC->lpVtbl->Range(TDOC, a, b, &r)) || !r) return;
    if (SUCCEEDED(r->lpVtbl->GetFont(r, &f)) && f) { f->lpVtbl->SetForeColor(f, (long)colOf(c)); f->lpVtbl->SetItalic(f, c == C_COM ? tomTrue : tomFalse); f->lpVtbl->SetBold(f, c == C_KW ? tomTrue : tomFalse); f->lpVtbl->Release(f); }
    r->lpVtbl->Release(r);
}
static void tomPaintL(long a, long b, int c) { tomPaint(a, b, c); }
/* 글꼴 이름을 코드 글꼴 (CODEFACE · 기본 Consolas) 로 되돌림 (한글 · 한자 · 가나 밖의 글자만): 한국어 입력기로 친 영문 · 빈칸이 RichEdit 의 자동 글꼴 (맑은 고딕) 로 들어가
 *   띄어쓰기 폭이 불러온 글과 달라지던 것 (0.9.7 뒤) — 칠할 때마다 그 줄의 영문 묶음을 고정폭 글꼴로 */
static int cjkCh(wchar_t c) { return c >= 0x1100 && !(c >= 0x2000 && c <= 0x206F); }   /* 0x2000~ = 문장 부호 (— · …) 는 고정폭 쪽 */
static void codeFace(long ca, const wchar_t *w, int L) {
    for (int i = 0; i < L;) {
        if (cjkCh(w[i])) { i++; continue; }
        int j = i; while (j < L && !cjkCh(w[j])) j++;
        if (TDOC) {
            ITextRange *r = NULL; ITextFont *f = NULL;
            if (SUCCEEDED(TDOC->lpVtbl->Range(TDOC, ca + i, ca + j, &r)) && r) {
                if (SUCCEEDED(r->lpVtbl->GetFont(r, &f)) && f) { f->lpVtbl->SetName(f, (BSTR)CODEF_B.s); f->lpVtbl->Release(f); }
                r->lpVtbl->Release(r);
            }
        } else {
            CHARFORMAT2W cf; ZeroMemory(&cf, sizeof cf); cf.cbSize = sizeof cf; cf.dwMask = CFM_FACE; wcscpy(cf.szFaceName, CODEFACE);
            CHARRANGE cr = {ca + i, ca + j}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr); SendMessageW(hEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
        }
        i = j;
    }
}
static void paintRangeL(long a, long b, int c) { paintRange((int)a, (int)b, c); }
/* [la, lb] 줄을 칠함 */
static void colorLines(int la, int lb) {
    if (!hEdit || CURD < 0) return;
    int n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0); if (la < 0) la = 0; if (lb >= n) lb = n - 1; if (la > lb) return;
    LONG ca = (LONG)SendMessageW(hEdit, EM_LINEINDEX, la, 0), cb = lb + 1 < n ? (LONG)SendMessageW(hEdit, EM_LINEINDEX, lb + 1, 0) : -1;
    if (ca < 0) return;
    if (cb < 0) { GETTEXTLENGTHEX gl = {GTL_NUMCHARS | GTL_PRECISE, 1200}; cb = (LONG)SendMessageW(hEdit, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0); }
    if (cb <= ca) return;
    int L = cb - ca; wchar_t *w = malloc((L + 2) * sizeof(wchar_t)); TEXTRANGEW tr = {{ca, cb}, w};
    L = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr); w[L] = 0;
    int lg = langOf(DOCS[CURD].path), st = lgBlock(lg) ? blockBefore(ca, lg) : lg == LG_JSON ? jsonDepthBefore(ca) : 0, fr = 0;
    COLORING = 1;
    DWORD em = (DWORD)SendMessageW(hEdit, EM_SETEVENTMASK, 0, 0);
    long fz = 0; CHARRANGE sel; POINT sp; int ro = 0;
    void (*pf)(long, long, int) = TDOC ? tomPaintL : paintRangeL;
    lkEnsure(lb + 2);
    int line = la, rs = -1, rst = 0;
    for (int s0 = 0; s0 <= L; line++) {
        int e = s0; while (e < L && w[e] != L'\r' && w[e] != L'\n') e++;
        int ne = e; if (ne < L && w[ne] == L'\r') ne++; if (ne < L && w[ne] == L'\n') ne++;
        int fin = s0 >= L;
        if (!fin) {
            unsigned key = 2166136261u ^ (unsigned)lg * 16777619u ^ (unsigned)st * 2654435761u;
            for (int k = s0; k < ne; k++) { key ^= w[k]; key *= 16777619u; }
            if (!key) key = 1;
            int dirty = !LKEY || line >= LKN || LKEY[line] != key;
            if (dirty && rs < 0) { rs = s0; rst = st; }
            if (!dirty && rs >= 0) fin = 2;
            if (LKEY && line < LKN) LKEY[line] = key;
        }
        if (fin && rs >= 0) {   /* 바뀐 줄 묶음 [rs, s0) 만 칠함 */
            if (!fr) {
                fr = 1; ro = (GetWindowLongPtrW(hEdit, GWL_STYLE) & ES_READONLY) != 0; if (ro && TDOC) SendMessageW(hEdit, EM_SETREADONLY, FALSE, 0);   /* 읽기 전용이면 TOM 이 서식을 바꾸지 않음 → 칠하는 동안만 풂 */
                if (TDOC) { TDOC->lpVtbl->Undo(TDOC, tomSuspend, NULL); TDOC->lpVtbl->Freeze(TDOC, &fz); }
                else { SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&sel); SendMessageW(hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&sp); SendMessageW(hEdit, WM_SETREDRAW, FALSE, 0); }
            }
            int n = s0 - rs; const wchar_t *ws = w + rs; LONG cs = ca + rs;
            pf(cs, cs + n, C_TEXT); codeFace(cs, ws, n);
            if (lg == LG_MD) mdColor(ws, n, cs, pf);
            else if (lg == LG_JSON) jsonColor(ws, n, cs, rst, pf);
            else if (lg == LG_JB) jbColor(ws, n, cs, pf);
            else if (lg != LG_PLAIN) codeColor(ws, n, cs, lg, rst, pf);   /* JB 가 아닌 파일 (js · C · … · 글자만은 색 없이) */
            rs = -1;
        }
        if (s0 >= L) break;
        st = lineState(w + s0, ne - s0, lg, st);
        s0 = ne > s0 ? ne : L;
    }
    if (fr) {
        if (TDOC) { TDOC->lpVtbl->Unfreeze(TDOC, &fz); TDOC->lpVtbl->Undo(TDOC, tomResume, NULL); if (ro) SendMessageW(hEdit, EM_SETREADONLY, TRUE, 0); }
        else { SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&sel); SendMessageW(hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&sp); SendMessageW(hEdit, WM_SETREDRAW, TRUE, 0); InvalidateRect(hEdit, NULL, FALSE); }
    }
    SendMessageW(hEdit, EM_SETEVENTMASK, 0, em);
    COLORING = 0; free(w);
}
/* 보이는 줄 (+ 위아래 조금 · 커서 줄) */
static void colorVisible(void) {
    if (!hEdit || CURD < 0 || COMPOSING) return;
    RECT r; GetClientRect(hEdit, &r); int vis = r.bottom / (SC(20) * ZOOM / 100 > 4 ? SC(20) * ZOOM / 100 : 4) + 2;
    int first = (int)SendMessageW(hEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
    CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    int cl = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax);
    colorLines(first - 4, first + vis + 4);
    if (cl < first - 4 || cl > first + vis + 4) colorLines(cl - 2, cl + 2);
}
/* 파일 전체: 보이는 줄은 바로 · 나머지는 뒤에서 */
static void recolor(void) {
    if (!hEdit || CURD < 0) return;
    lkReset(); LKLINES = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0);
    colorVisible();
    BGLINE = 0; SetTimer(hMain, TIMER_BGCOLOR, 15, NULL);
}
static void colorBackground(void) {
    if (BGLINE < 0 || CURD < 0) { KillTimer(hMain, TIMER_BGCOLOR); BGLINE = -1; return; }
    if (COMPOSING) return;
    int n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0);
    DWORD t0 = GetTickCount();
    while (BGLINE < n && GetTickCount() - t0 < 12) { colorLines(BGLINE, BGLINE + 79); BGLINE += 80; }   /* 한 번에 12ms 까지 */
    if (BGLINE >= n) { KillTimer(hMain, TIMER_BGCOLOR); BGLINE = -1; }
}

/* ================= 그림 · 소리 보기 (웹 판 imgview 처럼 · 읽기 전용 탭) =================
 *   그림: WIC 로 읽음 (png · jpg · gif · bmp · webp · ico) → 모눈 바탕 위에 · 크면 줄이고 작으면 그대로 (픽셀 그대로) · 아래에 크기
 *   소리: MCI (wav · mp3 · m4a · ogg 는 코덱이 있으면) → ▶ / ⏸ · ■ · 진행 막대 (누르면 그 자리로) · Space = 재생 / 일시 정지 */
static HWND hView, hWel;
static int mediaKind(const wchar_t *p) {
    const wchar_t *x = wcsrchr(p, L'.'); if (!x) return 0;
    static const wchar_t *IMG[] = {L".png", L".jpg", L".jpeg", L".gif", L".bmp", L".webp", L".ico", NULL}, *AUD[] = {L".wav", L".mp3", L".ogg", L".m4a", NULL};
    for (int i = 0; IMG[i]; i++) if (!_wcsicmp(x, IMG[i])) return 1;
    for (int i = 0; AUD[i]; i++) if (!_wcsicmp(x, AUD[i])) return 2;
    return 0;
}
static struct { wchar_t path[MAX_PATH], tmp[MAX_PATH], err[160]; int kind, ok, w, h, open, len, playing; unsigned char *px; unsigned long long bytes; RECT bPlay, bStop, bBar; } MV;
static void mediaClose(void) {
    if (MV.open) { mciSendStringW(L"close jbaud", NULL, 0, NULL); MV.open = 0; }
    if (MV.tmp[0]) DeleteFileW(MV.tmp);
    if (hView) KillTimer(hView, 1);
    free(MV.px); ZeroMemory(&MV, sizeof MV);
}
static int imgLoad(const wchar_t *p) {
    static const GUID CLSID_WIC = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
    static const GUID IID_WICF = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
    static const GUID FMT_PBGRA = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x10}};
    IWICImagingFactory *f = NULL; IWICBitmapDecoder *dec = NULL; IWICBitmapFrameDecode *fr = NULL; IWICFormatConverter *cv = NULL; int ok = 0;
    if (FAILED(CoCreateInstance(&CLSID_WIC, NULL, CLSCTX_INPROC_SERVER, &IID_WICF, (void **)&f)) || !f) return 0;
    if (SUCCEEDED(f->lpVtbl->CreateDecoderFromFilename(f, p, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) && dec
        && SUCCEEDED(dec->lpVtbl->GetFrame(dec, 0, &fr)) && fr && SUCCEEDED(f->lpVtbl->CreateFormatConverter(f, &cv)) && cv
        && SUCCEEDED(cv->lpVtbl->Initialize(cv, (IWICBitmapSource *)fr, &FMT_PBGRA, WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom))) {
        UINT w = 0, h = 0; cv->lpVtbl->GetSize(cv, &w, &h);
        if (w && h && (unsigned long long)w * h <= 64ull * 1024 * 1024) {
            MV.px = malloc((size_t)w * h * 4);
            if (MV.px && SUCCEEDED(cv->lpVtbl->CopyPixels(cv, NULL, w * 4, w * h * 4, MV.px))) { MV.w = (int)w; MV.h = (int)h; ok = 1; }
            else { free(MV.px); MV.px = NULL; }
        }
    }
    if (cv) cv->lpVtbl->Release(cv); if (fr) fr->lpVtbl->Release(fr); if (dec) dec->lpVtbl->Release(dec); f->lpVtbl->Release(f);
    return ok;
}
/* 비트레이트가 바뀌는 mp3 (VBR): MCI 는 길이를 첫 부분의 비트레이트로 어림잡아 길이와 옮길 자리가 틀림 → 임시 wav 로 풀어 그것을 재생 (30 분까지) */
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "../runtime/vendor/dr_mp3.h"
static int mp3Vbr(const unsigned char *d, size_t n) {
    static const short BR[2][16] = {{0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0}, {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0}}; static const int SR[4] = {44100, 48000, 32000, 0};
    size_t i = 0; int first = 0;
    if (n > 10 && !memcmp(d, "ID3", 3)) i = 10 + ((size_t)(d[6] & 127) << 21 | (size_t)(d[7] & 127) << 14 | (size_t)(d[8] & 127) << 7 | (size_t)(d[9] & 127));
    while (i + 4 <= n && !(d[i] == 0xFF && (d[i + 1] & 0xE6) == 0xE2)) i++;   /* 레이어 3 의 첫 프레임 */
    for (int k = 0; i + 4 <= n && d[i] == 0xFF && (d[i + 1] & 0xE6) == 0xE2; k++) {
        int v = (d[i + 1] >> 3) & 3, br = BR[v != 3][d[i + 2] >> 4], sr = SR[(d[i + 2] >> 2) & 3] / (v == 3 ? 1 : v == 2 ? 2 : 4); if (!br || !sr || v == 1) return 0;
        if (k) { if (!first) first = br; else if (br != first) return 1; }   /* 첫 프레임은 정보 프레임 (Xing · Info) 일 수 있어 뺌 */
        i += (size_t)((v == 3 ? 144 : 72) * br * 1000 / sr + ((d[i + 2] >> 1) & 1));
    }
    return 0;
}
static int mp3ToWav(const wchar_t *p, wchar_t *out) {   /* VBR mp3 면 임시 wav 를 만들고 1 */
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL), w; if (f == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER sz; DWORD n = 0, wn; unsigned char *d = NULL; int ok = 0; drmp3 *m = NULL; short *b = NULL;
    if (GetFileSizeEx(f, &sz) && sz.QuadPart > 0 && sz.QuadPart < 100 << 20 && (d = malloc((size_t)sz.QuadPart)) && !ReadFile(f, d, (DWORD)sz.QuadPart, &n, NULL)) n = 0;
    CloseHandle(f);
    if (n && mp3Vbr(d, n) && (m = malloc(sizeof *m)) && (b = malloc(8192 * 4)) && drmp3_init_memory(m, d, n, NULL)) {
        wchar_t t[MAX_PATH]; DWORD tl = GetTempPathW(MAX_PATH - 40, t); if (!tl || tl >= MAX_PATH - 40) t[0] = 0;
        _snwprintf(out, MAX_PATH, L"%lsjbdev-snd-%lu.wav", t, GetCurrentProcessId()); out[MAX_PATH - 1] = 0;
        w = CreateFileW(out, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
        if (w != INVALID_HANDLE_VALUE) {
            unsigned h[11] = {0x46464952, 0, 0x45564157, 0x20746d66, 16, 1 | m->channels << 16, m->sampleRate, m->sampleRate * m->channels * 2, m->channels * 2 | 16u << 16, 0x61746164, 0};
            unsigned long long tot = 0, k; DWORD fb = m->channels * 2; ok = WriteFile(w, h, 44, &wn, NULL);
            while (ok && (k = drmp3_read_pcm_frames_s16(m, 8192, b)) > 0) { tot += k; if (tot > 1800ull * m->sampleRate) ok = 0; else ok = WriteFile(w, b, (DWORD)k * fb, &wn, NULL) && wn == (DWORD)k * fb; }
            h[10] = (unsigned)(tot * fb); h[1] = h[10] + 36; if (ok) ok = tot > 0 && SetFilePointer(w, 0, NULL, FILE_BEGIN) == 0 && WriteFile(w, h, 44, &wn, NULL);
            CloseHandle(w); if (!ok) DeleteFileW(out);
        }
        drmp3_uninit(m);
    }
    free(m); free(b); free(d); return ok;
}
static int mciInt(const wchar_t *what) { wchar_t c[64], r[64] = L""; _snwprintf(c, 64, L"status jbaud %ls", what); c[63] = 0; mciSendStringW(c, r, 64, NULL); return _wtoi(r); }
static void mediaOpen(const wchar_t *p, int kind) {
    mediaClose(); wcsncpy(MV.path, p, MAX_PATH - 1); MV.kind = kind;
    WIN32_FILE_ATTRIBUTE_DATA fa; if (GetFileAttributesExW(p, GetFileExInfoStandard, &fa)) MV.bytes = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (kind == 1) MV.ok = imgLoad(p);
    else {
        wchar_t c[MAX_PATH + 64];
        static const wchar_t *TYPES[] = {L" type mpegvideo", L" type waveaudio", L"", NULL}; MCIERROR e = 1, e0 = 0;
        if (!_wcsicmp(wcsrchr(p, L'.'), L".mp3")) {
            if (mp3ToWav(p, MV.tmp)) { _snwprintf(c, MAX_PATH + 64, L"open \"%ls\" type waveaudio alias jbaud", MV.tmp); c[MAX_PATH + 63] = 0; e = mciSendStringW(c, NULL, 0, NULL); if (e) DeleteFileW(MV.tmp); }
            if (e) MV.tmp[0] = 0;
        }
        for (int t = 0; TYPES[t] && e; t++) {
            if (t == 1 && _wcsicmp(wcsrchr(p, L'.'), L".wav")) continue;
            _snwprintf(c, MAX_PATH + 64, L"open \"%ls\"%ls alias jbaud", p, TYPES[t]); c[MAX_PATH + 63] = 0;
            e = mciSendStringW(c, NULL, 0, NULL); if (e && !e0) e0 = e;
        }
        if (e) { mciGetErrorStringW(e0, MV.err, 160); MV.ok = 0; goto done; }
        MV.open = 1; mciSendStringW(L"set jbaud time format milliseconds", NULL, 0, NULL);
        MV.len = mciInt(L"length"); MV.ok = 1;
    }
done:
    if (hView) InvalidateRect(hView, NULL, FALSE);
}
static void audPlay(void) {
    if (!MV.open) return;
    if (MV.playing) { mciSendStringW(L"pause jbaud", NULL, 0, NULL); MV.playing = 0; KillTimer(hView, 1); }
    else { if (MV.len && mciInt(L"position") >= MV.len - 30) mciSendStringW(L"seek jbaud to start", NULL, 0, NULL); mciSendStringW(L"play jbaud", NULL, 0, NULL); MV.playing = 1; SetTimer(hView, 1, 100, NULL); }
    InvalidateRect(hView, NULL, FALSE);
}
static void audStop(void) { if (!MV.open) return; mciSendStringW(L"stop jbaud", NULL, 0, NULL); mciSendStringW(L"seek jbaud to start", NULL, 0, NULL); MV.playing = 0; KillTimer(hView, 1); InvalidateRect(hView, NULL, FALSE); }
static void audSeek(int ms) {
    if (!MV.open || !MV.len) return; if (ms < 0) ms = 0; if (ms > MV.len) ms = MV.len;
    wchar_t c[64]; _snwprintf(c, 64, L"seek jbaud to %d", ms); c[63] = 0; mciSendStringW(c, NULL, 0, NULL);
    if (MV.playing) mciSendStringW(L"play jbaud", NULL, 0, NULL);
    InvalidateRect(hView, NULL, FALSE);
}
static void fmtTime(wchar_t *o, int ms) { int s = ms / 1000; _snwprintf(o, 16, L"%d:%02d", s / 60, s % 60); o[15] = 0; }
static void fmtBytes(wchar_t *o, unsigned long long b) { if (b < 1024) _snwprintf(o, 32, L"%llu B", b); else if (b < 1048576) _snwprintf(o, 32, L"%.1f KB", b / 1024.0); else _snwprintf(o, 32, L"%.1f MB", b / 1048576.0); o[31] = 0; }
static void viewPaint(HDC dc, int W, int H) {
    fillRect(dc, 0, 0, W, H, TH.bg);
    wchar_t sz[32], cap[MAX_PATH + 96]; fmtBytes(sz, MV.bytes);
    if (MV.kind == 1) {
        if (!MV.ok) { textAt(dc, hFontUI, TH.dim, 0, 0, W, H, T(S_NOIMG), DT_CENTER | DT_VCENTER | DT_SINGLELINE); return; }
        int capH = SC(30), aw = W - SC(32), ah = H - SC(32) - capH; if (aw < 8 || ah < 8) return;
        double k = 1.0; if (MV.w > aw) k = (double)aw / MV.w; if (MV.h * k > ah) k = (double)ah / MV.h;
        int dw = (int)(MV.w * k + 0.5), dh = (int)(MV.h * k + 0.5); if (dw < 1) dw = 1; if (dh < 1) dh = 1;
        int x0 = (W - dw) / 2, y0 = SC(16) + (ah - dh) / 2;
        BITMAPINFO bi; ZeroMemory(&bi, sizeof bi); bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = dw; bi.bmiHeader.biHeight = -dh; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        unsigned char *out = NULL; HBITMAP db = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&out, NULL, 0);
        if (db && out) {
            int cell = SC(8); COLORREF c1 = TH.bg, c2 = mix(TH.bg, TH.text, 20);
            for (int y = 0; y < dh; y++) {
                int sy = (int)((long long)y * MV.h / dh); const unsigned char *srow = MV.px + (size_t)sy * MV.w * 4; unsigned char *d = out + (size_t)y * dw * 4;
                for (int x = 0; x < dw; x++) {
                    const unsigned char *sp = srow + (size_t)((long long)x * MV.w / dw) * 4; COLORREF bg = ((x / cell + y / cell) & 1) ? c2 : c1; int ia = 255 - sp[3];
                    d[0] = (unsigned char)(sp[0] + GetBValue(bg) * ia / 255); d[1] = (unsigned char)(sp[1] + GetGValue(bg) * ia / 255); d[2] = (unsigned char)(sp[2] + GetRValue(bg) * ia / 255); d[3] = 255; d += 4;
                }
            }
            HDC md = CreateCompatibleDC(dc); HGDIOBJ ob = SelectObject(md, db); BitBlt(dc, x0, y0, dw, dh, md, 0, 0, SRCCOPY); SelectObject(md, ob); DeleteDC(md);
        }
        if (db) DeleteObject(db);
        _snwprintf(cap, MAX_PATH + 96, L"%ls  ·  %d × %d  ·  %ls%ls", baseName(MV.path), MV.w, MV.h, sz, k < 1.0 ? L"  ·  ↓" : L""); cap[MAX_PATH + 95] = 0;
        textAt(dc, hFontCode, TH.dim, 0, H - SC(16) - capH, W, capH, cap, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }
    /* 소리 */
    int cy = H / 2, bw = W - SC(80); if (bw > SC(520)) bw = SC(520); int bx = (W - bw) / 2;
    _snwprintf(cap, MAX_PATH + 96, L"%ls  ·  %ls", baseName(MV.path), sz); cap[MAX_PATH + 95] = 0;
    textAt(dc, hFontBold, TH.text, 0, cy - SC(86), W, SC(24), cap, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (!MV.ok) {
        textAt(dc, hFontUI, TH.dim, 0, cy - SC(40), W, SC(24), T(S_NOAUDIO), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (MV.err[0]) textAt(dc, hFontSmall, TH.dim, SC(20), cy - SC(12), W - SC(40), SC(40), MV.err, DT_CENTER | DT_TOP | DT_WORDBREAK);   /* MCI 가 알려 준 까닭 (소리 장치 없음 등) */
        ZeroMemory(&MV.bPlay, sizeof(RECT) * 3); return;
    }
    int pos = MV.open ? mciInt(L"position") : 0; if (MV.len && pos > MV.len) pos = MV.len;
    SetRect(&MV.bBar, bx, cy - SC(12), bx + bw, cy + SC(12));
    roundRect(dc, bx, cy - SC(3), bw, SC(6), SC(3), TH.panel2, TH.panel2);
    int fw = MV.len ? (int)((long long)bw * pos / MV.len) : 0; if (fw > 0) roundRect(dc, bx, cy - SC(3), fw, SC(6), SC(3), TH.accent, TH.accent);
    roundRect(dc, bx + fw - SC(6), cy - SC(6), SC(12), SC(12), SC(6), TH.text, TH.text);
    wchar_t t1[16], t2[16], tt[40]; fmtTime(t1, pos); fmtTime(t2, MV.len); _snwprintf(tt, 40, L"%ls / %ls", t1, t2); tt[39] = 0;
    textAt(dc, hFontCode, TH.dim, 0, cy + SC(12), W, SC(24), tt, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    int s = SC(40), gy = cy + SC(46);
    SetRect(&MV.bPlay, W / 2 - s - SC(6), gy, W / 2 - SC(6), gy + s); SetRect(&MV.bStop, W / 2 + SC(6), gy, W / 2 + SC(6) + s, gy + s);
    roundRect(dc, MV.bPlay.left, gy, s, s, SC(6), TH.panel2, TH.panel2); roundRect(dc, MV.bStop.left, gy, s, s, SC(6), TH.panel2, TH.panel2);
    HBRUSH br = CreateSolidBrush(TH.text); HGDIOBJ ob = SelectObject(dc, br); HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    int px = MV.bPlay.left, m = SC(13);
    if (MV.playing) { Rectangle(dc, px + m, gy + m, px + m + SC(5), gy + s - m + 1); Rectangle(dc, px + s - m - SC(5), gy + m, px + s - m, gy + s - m + 1); }
    else { POINT tri[3] = {{px + m + SC(2), gy + m - SC(1)}, {px + s - m + SC(2), gy + s / 2}, {px + m + SC(2), gy + s - m + SC(1)}}; Polygon(dc, tri, 3); }
    Rectangle(dc, MV.bStop.left + m, gy + m, MV.bStop.left + s - m + 1, gy + s - m + 1);
    SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(br);
}
static LRESULT CALLBACK ViewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC wdc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HDC dc = CreateCompatibleDC(wdc); HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom); HGDIOBJ ob = SelectObject(dc, bm);
        viewPaint(dc, r.right, r.bottom);
        BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc);
        EndPaint(h, &ps); return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: InvalidateRect(h, NULL, FALSE); return 0;
    case WM_TIMER:
        if (wp == 1) { wchar_t md[32] = L""; mciSendStringW(L"status jbaud mode", md, 32, NULL); if (wcscmp(md, L"playing")) { MV.playing = 0; KillTimer(h, 1); } InvalidateRect(h, NULL, FALSE); }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}; SetFocus(h);
        if (MV.kind != 2) return 0;
        if (PtInRect(&MV.bPlay, pt)) audPlay(); else if (PtInRect(&MV.bStop, pt)) audStop();
        else if (PtInRect(&MV.bBar, pt) && MV.bBar.right > MV.bBar.left) audSeek((int)((long long)(pt.x - MV.bBar.left) * MV.len / (MV.bBar.right - MV.bBar.left)));
        return 0;
    }
    case WM_KEYDOWN: if (wp == VK_SPACE && MV.kind == 2) { audPlay(); return 0; } break;
    case WM_SETCURSOR: { POINT pt; GetCursorPos(&pt); ScreenToClient(h, &pt); if (MV.kind == 2 && (PtInRect(&MV.bPlay, pt) || PtInRect(&MV.bStop, pt) || PtInRect(&MV.bBar, pt))) { SetCursor(LoadCursor(NULL, IDC_HAND)); return TRUE; } break; }
    }
    return DefWindowProcW(h, msg, wp, lp);
}
/* 지금 탭이 그림 · 소리면 보기 · 아니면 코드 칸 */
static int plViewFor(int d); static int sideMaxOn(void);
static void viewSync(void) {
    int media = CURD >= 0 && ISMEDIA(DOCS[CURD]), pv = plViewFor(CURD);   /* pv = 이 탭을 맡은 플러그인 화면 (API 2 view · -1 = 없음) */
    if (hWel && IsWindowVisible(hWel)) return;
    if (sideMaxOn()) { if (hView) ShowWindow(hView, SW_HIDE); if (hEdit) ShowWindow(hEdit, SW_HIDE); if (hGut) ShowWindow(hGut, SW_HIDE); for (int k = 0; k < NPLV; k++) ShowWindow(PLV[k].h, SW_HIDE); return; }   /* 사이드바 전체화면 */
    if (hView) ShowWindow(hView, media ? SW_SHOW : SW_HIDE);
    if (hEdit) ShowWindow(hEdit, media || pv >= 0 ? SW_HIDE : SW_SHOW);
    if (hGut) ShowWindow(hGut, media || pv >= 0 || HIDEP[JDH_PANE_GUTTER] ? SW_HIDE : SW_SHOW);
    for (int k = 0; k < NPLV; k++) ShowWindow(PLV[k].h, k == pv ? SW_SHOW : SW_HIDE);
}

/* ================= 탭 · 열기 · 저장 ================= */
static void setTitle(void) {
    wchar_t t[MAX_PATH * 2];
    if (SOLO) _snwprintf(t, MAX_PATH * 2, L"%ls%ls — JawBreaker Dev.", CURD >= 0 && DOCS[CURD].dirty ? L"● " : L"", CURD >= 0 ? baseName(DOCS[CURD].path) : L"");
    else if (!PROJ[0]) _snwprintf(t, MAX_PATH * 2, L"JawBreaker Dev. — %ls", T(S_TITLE_NONE));
    else _snwprintf(t, MAX_PATH * 2, L"JawBreaker Dev. — %ls%ls%ls", baseName(PROJ), CURD >= 0 ? L" · " : L"", CURD >= 0 ? baseName(DOCS[CURD].path) : L"");
    if (SAFE) { size_t L = wcslen(t); _snwprintf(t + L, MAX_PATH * 2 - L, L"  [%ls]", T(S_SAFE_BADGE)); }
    t[MAX_PATH * 2 - 1] = 0; SetWindowTextW(hMain, t);
}
static void tabsChanged(void) { if (hTabs) InvalidateRect(hTabs, NULL, FALSE); if (hPath) InvalidateRect(hPath, NULL, FALSE); if (hGut) InvalidateRect(hGut, NULL, FALSE); }
static void tabLabel(int i) { (void)i; tabsChanged(); }
/* 지금 탭의 글자 · 선택 · 스크롤을 DOCS 에 기억 */
static void docStash(void) {
    if (CURD < 0 || DOCS[CURD].kind) return;
    Doc *d = &DOCS[CURD]; free(d->text); d->text = editText();
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&d->sel); SendMessageW(hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&d->scroll);
}
static void docShow(int i) {
    CURD = i; tabsChanged();
    plFire(JDH_EV_TAB, i >= 0 ? DOCS[i].path : L"");   /* API 2: view() 창이 다시 읽음 */
    if (i < 0 || !ISMEDIA(DOCS[i])) mediaClose();
    viewSync();
    if (BELOWON >= 0) { layout(); InvalidateRect(hMain, NULL, FALSE); }   /* 폴더 아래 창 아이콘: 플러그인 탭에서만 */
    if (i >= 0 && DOCS[i].kind == 3) { setTitle(); status(L""); if (DOCS[i].pv > 0) SetFocus(PLV[DOCS[i].pv - 1].h); return; }   /* 플러그인 탭 */
    if (i >= 0 && DOCS[i].kind) {   /* 그림 · 소리 */
        if (_wcsicmp(MV.path, DOCS[i].path)) mediaOpen(DOCS[i].path, DOCS[i].kind);
        setTitle(); status(L""); SetFocus(hView); return;
    }
    COLORING = 1;
    if (i < 0) { SetWindowTextW(hEdit, L""); SendMessageW(hEdit, EM_SETREADONLY, TRUE, 0); COLORING = 0; setTitle(); return; }
    Doc *d = &DOCS[i];
    SetWindowTextW(hEdit, d->text ? d->text : L""); SendMessageW(hEdit, EM_SETREADONLY, d->ro, 0);
    { CHARRANGE all = {0, -1}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&all); PARAFORMAT2 pf; ZeroMemory(&pf, sizeof pf); pf.cbSize = sizeof pf; pf.dwMask = PFM_LINESPACING; pf.bLineSpacingRule = 4; pf.dyLineSpacing = 330 * ZOOM / 100; SendMessageW(hEdit, EM_SETPARAFORMAT, 0, (LPARAM)&pf); }
    SendMessageW(hEdit, EM_EMPTYUNDOBUFFER, 0, 0);
    COLORING = 0;
    recolor();
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&d->sel); SendMessageW(hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&d->scroll);
    setTitle(); status(L"");
    lintShown(i);   /* 오류 줄 다시 칠함 · 검사 전이면 검사 */
    SetFocus(hEdit);
}
/* 탭의 글 → 파일의 바이트 (열 때의 글자 방식 · 줄 끝 그대로) */
static char *docBytes(Doc *d, DWORD *n) {
    if (d->enc == EN_U8 && !d->crlf) return wideToUtf8(d->text, n);
    size_t L = wcslen(d->text); wchar_t *w = malloc((L * 2 + 1) * sizeof(wchar_t)); int o = 0;
    for (size_t i = 0; i < L; i++) { wchar_t c = d->text[i]; if (c == L'\r' || c == L'\n') { if (c == L'\r' && d->text[i + 1] == L'\n') i++; if (d->crlf) w[o++] = L'\r'; w[o++] = L'\n'; } else w[o++] = c; }
    w[o] = 0; char *b;
    if (d->enc == EN_ANSI) {
        BOOL lost = FALSE; int m = WideCharToMultiByte(sysCp(), WC_NO_BEST_FIT_CHARS, w, o, NULL, 0, NULL, &lost);
        if (!lost) { b = malloc(m + 1); WideCharToMultiByte(sysCp(), WC_NO_BEST_FIT_CHARS, w, o, b, m, NULL, NULL); *n = (DWORD)m; free(w); return b; }
        d->enc = EN_U8; logLine(T(S_ENC_UTF8), baseName(d->path));   /* 옛 방식에 없는 글자가 들어옴 → UTF-8 로 */
    }
    if (d->enc == EN_RAW) {
        int lost = 0; for (int i = 0; i < o; i++) lost |= w[i] > 255;
        if (!lost) { b = malloc(o + 1); for (int i = 0; i < o; i++) b[i] = (char)w[i]; *n = (DWORD)o; free(w); return b; }
        d->enc = EN_U8; logLine(T(S_ENC_UTF8), baseName(d->path));
    }
    if (d->enc == EN_16L || d->enc == EN_16B) {
        b = malloc(o * 2 + 3); int k = 0; for (int i = -1; i < o; i++) { unsigned v = i < 0 ? 0xFEFF : w[i]; char x = (char)(v & 255), y = (char)(v >> 8); b[k++] = d->enc == EN_16L ? x : y; b[k++] = d->enc == EN_16L ? y : x; }
        *n = (DWORD)k; free(w); return b;
    }
    int m = WideCharToMultiByte(CP_UTF8, 0, w, o, NULL, 0, NULL, NULL), h = d->enc == EN_BOM ? 3 : 0; b = malloc(m + h + 1);
    if (h) memcpy(b, "\xEF\xBB\xBF", 3); WideCharToMultiByte(CP_UTF8, 0, w, o, b + h, m, NULL, NULL); *n = (DWORD)(m + h); free(w); return b;
}
static int saveDoc(int i) {
    if (i < 0 || DOCS[i].ro || !DOCS[i].dirty) return 1;
    int late = 0; if (i == CURD) docStash();
    if (lintable(i)) {   /* JB 문법 오류가 있으면 저장하지 않음 */
        int ln = lintNow(i, LINT_SAVE_MS);
        if (ln > 0) { logLine(T(S_LINT_BLOCK), baseName(DOCS[i].path), ln, DOCS[i].lintMsg); status(T(S_LINT_BLOCK), baseName(DOCS[i].path), ln, DOCS[i].lintMsg); MessageBeep(MB_ICONERROR); return 0; }
        if (ln < 0) { logLine(T(S_LINT_SLOW), baseName(DOCS[i].path)); late = 1; }
    }
    DWORD n; char *b = docBytes(&DOCS[i], &n); int ok = writeFileA(DOCS[i].path, b, n); free(b);
    if (ok) { DOCS[i].dirty = 0; tabLabel(i); status(T(S_SAVED), baseName(DOCS[i].path)); plFire(JDH_EV_SAVE, DOCS[i].path); if (late) lintStart(i); }
    if (ok && !GLNOTE && wcsstr(DOCS[i].text, L"setGL(") && wcsstr(DOCS[i].text, L"GLManager")) {   /* glm.setGL 이 든 파일을 처음 저장할 때 한 번만 안내 */
        GLNOTE = 1; cfgSave();
        if (SELFTEST) logLine(L"[selftest] glnote"); else MessageBoxW(hMain, T(S_GLNOTE), L"JawBreaker Dev. — GLManager", MB_OK | MB_ICONINFORMATION);
    }
    if (!ok) msgf(MB_ICONERROR, T(S_FAILFILE), DOCS[i].path);   /* 예전: GLManager 안내 if 의 else 로 붙어 저장할 때마다 실패 창이 뜸 */
    return ok;
}
static int saveAll(void) { for (int i = 0; i < NDOCS; i++) if (!saveDoc(i)) return 0; return 1; }
/* 지금 도는 게임이 끼워진 플러그인 탭 (Emulator) — 코드를 직접 저장하거나 그 탭을 닫으면 게임도 끔 · 따로 뜬 창 · 서버 · 자동 저장은 그대로 */
static wchar_t RUNTAB[MAX_PATH]; static void cmdStop(void);
static void saveUser(int one) {   /* one = 그 파일만 · -1 = 모두 */
    int code = 0;
    for (int i = one < 0 ? 0 : one; i < NDOCS && (one < 0 || i == one); i++) {
        int k = langOf(DOCS[i].path), was = DOCS[i].dirty && !DOCS[i].kind && (k == LG_JB || k == LG_C || k == LG_CPP || k == LG_CS || k == LG_JS || k == LG_PY), ok = saveDoc(i);
        if (was && !DOCS[i].dirty) code = 1;
        if (!ok) break;   /* 문법 오류로 저장을 막은 파일 */
    }
    if (code && RUNTAB[0]) cmdStop();
    tabsChanged();
}
/* 고친 것이 있으면 저장할지 물음 — 0 = 취소 */
static int askSaveDoc(int i) {
    if (i < 0 || !DOCS[i].dirty) return 1;
    if (SELFTEST) return saveDoc(i);
    wchar_t m[MAX_PATH + 64]; _snwprintf(m, MAX_PATH + 64, T(S_ASKSAVE), baseName(DOCS[i].path)); m[MAX_PATH + 63] = 0;
    int r = MessageBoxW(hMain, m, L"JawBreaker Dev.", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDCANCEL) return 0;
    if (r == IDYES) return saveDoc(i);
    DOCS[i].dirty = 0; return 1;
}
static int askSaveAll(void) { if (CURD >= 0) docStash(); for (int i = 0; i < NDOCS; i++) if (!askSaveDoc(i)) return 0; return 1; }
/* ================= 자동 저장 · 앰비언트 음악 · 볼륨 · 프로젝트 아이콘 ================= */
#define TIMER_AUTOSAVE 7
#define SNACKS_URL L"https://yeongdukdaegae.github.io/JBH/"
/* 폴더 새로고침: 정한 초마다 프로젝트 폴더의 이름 · 크기 · 시각을 훑어 바뀌었을 때만 파일 목록을 다시 읽음 (깜빡임 없음) */
#define TIMER_DIRSYNC 9
static unsigned long long DSSIG; static int DSN;
static void dsWalk(const wchar_t *dir, int depth, unsigned long long *h) {
    if (depth > 12 || DSN > 20000) return;
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd; HANDLE f = FindFirstFileW(pat, &fd); if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.') continue;
        int isd = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (isd && depth == 0 && !_wcsicmp(fd.cFileName, L"build")) continue;
        DSN++; for (const wchar_t *c = fd.cFileName; *c; c++) *h = (*h ^ (unsigned)*c) * 1099511628211ull;
        *h = (*h ^ (unsigned)depth ^ ((unsigned long long)isd << 8)) * 1099511628211ull;
        if (isd) { wchar_t full[MAX_PATH]; _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName); full[MAX_PATH - 1] = 0; dsWalk(full, depth + 1, h); *h = (*h ^ 0x2Fu) * 1099511628211ull; }
    } while (FindNextFileW(f, &fd));
    FindClose(f);
}
static unsigned long long dsSig(void) { unsigned long long h = 1469598103934665603ull; DSN = 0; if (PROJ[0]) dsWalk(PROJ, 0, &h); return h; }
static void dirsyncArm(void) { if (!hMain) return; KillTimer(hMain, TIMER_DIRSYNC); DSSIG = dsSig(); if (DIRSYNC > 0) SetTimer(hMain, TIMER_DIRSYNC, (UINT)DIRSYNC * 1000u, NULL); }
static void dirsyncTick(void) { if (!PROJ[0] || SOLO) return; unsigned long long s = dsSig(); if (s != DSSIG) { DSSIG = s; treeReload(); } }
static void autosaveArm(void) { if (!hMain) return; KillTimer(hMain, TIMER_AUTOSAVE); if (AUTOSAVE > 0) SetTimer(hMain, TIMER_AUTOSAVE, (UINT)AUTOSAVE * 60000u, NULL); }
static int ASPEND; static int autosaveNow(void);
static int autosaveNow(void) {   /* 고친 글 파일만 조용히 저장 (실패해도 창 없이 · 다음 차례에 다시) */
    int n = 0;
    for (int i = 0; i < NDOCS; i++) {
        if (DOCS[i].ro || DOCS[i].kind || !DOCS[i].dirty) continue;
        if (i == CURD) { if (COMPOSING) continue; docStash(); }
        if (lintable(i) && DOCS[i].lintVer != DOCS[i].ver) { if (i == CURD) { ASPEND = 1; lintStart(i); } continue; }   /* 아직 검사 전 = 뒤에서 검사 → 끝나면 (lintDone) 다시 자동 저장 */
        if (lintable(i) && DOCS[i].lintLn > 0) continue;   /* 검사를 통과한 글만 (오류 · 아직 검사 전 = 건너뜀 · 멈추지 않게 기다리지 않음) */
        DWORD len; char *b = docBytes(&DOCS[i], &len); int ok = writeFileA(DOCS[i].path, b, len); free(b);
        if (ok) { DOCS[i].dirty = 0; tabLabel(i); plFire(JDH_EV_SAVE, DOCS[i].path); n++; }
    }
    if (n) status(T(S_AUTOSAVED), n);
    return n;
}
/* 프로젝트 볼륨 = Dev. 에서 띄우는 게임 (▶ · Emulator) 의 소리 크기 — 자식에게 JB_MASTER_VOL (0 ~ 100) 로 넘김 (실행기 audio.c) */
static void projVolEnv(void) { if (PROJVOL >= 100) SetEnvironmentVariableW(L"JB_MASTER_VOL", NULL); else { wchar_t v[8]; _snwprintf(v, 8, L"%d", PROJVOL < 0 ? 0 : PROJVOL); v[7] = 0; SetEnvironmentVariableW(L"JB_MASTER_VOL", v); } }
/* 앰비언트 음악: MCI (mpegvideo = mp3 · wav · …) · 끝나면 MM_MCINOTIFY 로 처음부터 다시 */
static void ambClose(void) { if (AMBOPEN) { mciSendStringW(L"close jbamb", NULL, 0, NULL); AMBOPEN = 0; } AMBPLAYING = AMBPAUSED = 0; if (hWel) InvalidateRect(hWel, NULL, FALSE); }
static void ambVolApply(void) { if (!AMBOPEN) return; wchar_t c[64]; _snwprintf(c, 64, L"setaudio jbamb volume to %d", AMBVOL * 10); c[63] = 0; mciSendStringW(c, NULL, 0, NULL); }
static int ambPlay(void) {
    ambClose(); if (!AMBPATH[0] || !fileExists(AMBPATH)) return 0;
    wchar_t c[MAX_PATH + 64]; _snwprintf(c, MAX_PATH + 64, L"open \"%ls\" type mpegvideo alias jbamb", AMBPATH); c[MAX_PATH + 63] = 0;
    if (mciSendStringW(c, NULL, 0, NULL)) { _snwprintf(c, MAX_PATH + 64, L"open \"%ls\" alias jbamb", AMBPATH); c[MAX_PATH + 63] = 0; if (mciSendStringW(c, NULL, 0, NULL)) return 0; }
    AMBOPEN = 1; ambVolApply();
    if (mciSendStringW(L"play jbamb from 0 notify", NULL, 0, hMain)) { ambClose(); return 0; }
    AMBPLAYING = 1; if (hWel) InvalidateRect(hWel, NULL, FALSE); return 1;
}
static void ambNotify(WPARAM wp, LPARAM lp) {   /* 한 번 다 틀었으면 처음부터 (반복) */
    if (wp == MCI_NOTIFY_SUCCESSFUL && AMBOPEN && AMBPLAYING && (MCIDEVICEID)lp == mciGetDeviceIDW(L"jbamb")) mciSendStringW(L"play jbamb from 0 notify", NULL, 0, hMain);
}
static void ambPauseToggle(void) {   /* 시작 창의 「지금 재생」 을 누르면 잠깐 멈춤 · 다시 */
    if (!AMBOPEN) { if (AMBON) ambPlay(); return; }
    if (AMBPLAYING) { mciSendStringW(L"pause jbamb", NULL, 0, NULL); AMBPLAYING = 0; AMBPAUSED = 1; }
    else { mciSendStringW(L"resume jbamb", NULL, 0, NULL); AMBPLAYING = 1; AMBPAUSED = 0; }
    if (hWel) InvalidateRect(hWel, NULL, FALSE);
}
static void ambTitle(wchar_t *o, int n) { wcsncpy(o, baseName(AMBPATH), n - 1); o[n - 1] = 0; wchar_t *d = wcsrchr(o, L'.'); if (d && d != o) *d = 0; }
/* 그림 (WIC) → sz × sz 정사각형 (비율 유지 · 가운데 · 투명 여백) BGRA · pm = 알파를 미리 곱함 (그리기용) */
static const GUID G_WICF = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
static const GUID G_IWICF = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
static const GUID G_BGRA = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0f}};
static const GUID G_PBGRA = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x10}};
static const GUID G_PNG = {0x1b7cfaf4, 0x713f, 0x473c, {0xbb, 0xcd, 0x61, 0x37, 0x42, 0x5f, 0xae, 0xaf}};
static unsigned char *wicSquare(const wchar_t *p, int sz, int pm) {
    IWICImagingFactory *f = NULL; IWICBitmapDecoder *dec = NULL; IWICBitmapFrameDecode *fr = NULL; IWICBitmapScaler *sc = NULL; IWICFormatConverter *cv = NULL; unsigned char *out = NULL;
    if (FAILED(CoCreateInstance(&G_WICF, NULL, CLSCTX_INPROC_SERVER, &G_IWICF, (void **)&f)) || !f) return NULL;
    UINT W = 0, H = 0;
    if (SUCCEEDED(f->lpVtbl->CreateDecoderFromFilename(f, p, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) && dec
        && SUCCEEDED(dec->lpVtbl->GetFrame(dec, 0, &fr)) && fr && SUCCEEDED(fr->lpVtbl->GetSize(fr, &W, &H)) && W && H && W <= 16384 && H <= 16384) {
        int sw = W >= H ? sz : (int)((UINT64)W * sz / H), sh = W >= H ? (int)((UINT64)H * sz / W) : sz; if (sw < 1) sw = 1; if (sh < 1) sh = 1;
        if (SUCCEEDED(f->lpVtbl->CreateBitmapScaler(f, &sc)) && sc && SUCCEEDED(sc->lpVtbl->Initialize(sc, (IWICBitmapSource *)fr, (UINT)sw, (UINT)sh, WICBitmapInterpolationModeFant))
            && SUCCEEDED(f->lpVtbl->CreateFormatConverter(f, &cv)) && cv && SUCCEEDED(cv->lpVtbl->Initialize(cv, (IWICBitmapSource *)sc, pm ? &G_PBGRA : &G_BGRA, WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom))) {
            unsigned char *tmp = malloc((size_t)sw * sh * 4);
            if (tmp && SUCCEEDED(cv->lpVtbl->CopyPixels(cv, NULL, (UINT)sw * 4, (UINT)(sw * sh * 4), tmp))) {
                out = calloc((size_t)sz * sz, 4); int ox = (sz - sw) / 2, oy = (sz - sh) / 2;
                if (out) for (int y = 0; y < sh; y++) memcpy(out + ((size_t)(oy + y) * sz + ox) * 4, tmp + (size_t)y * sw * 4, (size_t)sw * 4);
            }
            free(tmp);
        }
    }
    if (cv) cv->lpVtbl->Release(cv); if (sc) sc->lpVtbl->Release(sc); if (fr) fr->lpVtbl->Release(fr); if (dec) dec->lpVtbl->Release(dec); f->lpVtbl->Release(f);
    return out;
}
static int wicSavePng(const wchar_t *path, const unsigned char *px, int w, int h) {
    IWICImagingFactory *f = NULL; IWICStream *st = NULL; IWICBitmapEncoder *enc = NULL; IWICBitmapFrameEncode *fe = NULL; IPropertyBag2 *pb = NULL; int ok = 0;
    if (FAILED(CoCreateInstance(&G_WICF, NULL, CLSCTX_INPROC_SERVER, &G_IWICF, (void **)&f)) || !f) return 0;
    WICPixelFormatGUID pf = G_BGRA;
    if (SUCCEEDED(f->lpVtbl->CreateStream(f, &st)) && st && SUCCEEDED(st->lpVtbl->InitializeFromFilename(st, path, GENERIC_WRITE))
        && SUCCEEDED(f->lpVtbl->CreateEncoder(f, &G_PNG, NULL, &enc)) && enc && SUCCEEDED(enc->lpVtbl->Initialize(enc, (IStream *)st, WICBitmapEncoderNoCache))
        && SUCCEEDED(enc->lpVtbl->CreateNewFrame(enc, &fe, &pb)) && fe && SUCCEEDED(fe->lpVtbl->Initialize(fe, pb)) && SUCCEEDED(fe->lpVtbl->SetSize(fe, (UINT)w, (UINT)h))
        && SUCCEEDED(fe->lpVtbl->SetPixelFormat(fe, &pf)) && !memcmp(&pf, &G_BGRA, sizeof pf)
        && SUCCEEDED(fe->lpVtbl->WritePixels(fe, (UINT)h, (UINT)w * 4, (UINT)(w * h * 4), (BYTE *)px)) && SUCCEEDED(fe->lpVtbl->Commit(fe)) && SUCCEEDED(enc->lpVtbl->Commit(enc))) ok = 1;
    if (pb) pb->lpVtbl->Release(pb); if (fe) fe->lpVtbl->Release(fe); if (enc) enc->lpVtbl->Release(enc); if (st) st->lpVtbl->Release(st); f->lpVtbl->Release(f);
    return ok;
}
/* .ico: 크기마다 32bpp DIB (+ AND 가면 0) — 윈도우 탐색기 · EXE 리소스 (jdh build exe 가 프로젝트의 icon.ico 를 씀) */
static int icoSave(const wchar_t *path, unsigned char *const *im, const int *sz, int n) {
    size_t tot = 6 + 16 * (size_t)n; for (int i = 0; i < n; i++) tot += 40 + (size_t)sz[i] * sz[i] * 4 + (size_t)((sz[i] + 31) / 32 * 4) * sz[i];
    unsigned char *b = calloc(1, tot); if (!b) return 0;
    b[2] = 1; b[4] = (unsigned char)n; size_t off = 6 + 16 * (size_t)n;
    for (int i = 0; i < n; i++) {
        int s = sz[i]; size_t mask = (size_t)((s + 31) / 32 * 4) * s, bytes = 40 + (size_t)s * s * 4 + mask; unsigned char *e = b + 6 + 16 * i;
        e[0] = e[1] = (unsigned char)(s >= 256 ? 0 : s); e[4] = 1; e[6] = 32; memcpy(e + 8, &(DWORD){(DWORD)bytes}, 4); memcpy(e + 12, &(DWORD){(DWORD)off}, 4);
        BITMAPINFOHEADER bh; ZeroMemory(&bh, sizeof bh); bh.biSize = 40; bh.biWidth = s; bh.biHeight = s * 2; bh.biPlanes = 1; bh.biBitCount = 32; bh.biSizeImage = (DWORD)(bytes - 40);
        memcpy(b + off, &bh, 40);
        for (int y = 0; y < s; y++) memcpy(b + off + 40 + (size_t)y * s * 4, im[i] + (size_t)(s - 1 - y) * s * 4, (size_t)s * 4);   /* 아래에서 위로 */
        off += bytes;
    }
    int ok = writeFileA(path, (const char *)b, (DWORD)tot); free(b); return ok;
}
/* 그리기용 캐시: 프로젝트 폴더의 icon.png (없으면 icon.ico) → sz × sz DIB (미리 곱한 알파) */
typedef struct { wchar_t dir[MAX_PATH]; int sz; FILETIME mt; HBITMAP bm; } IcoC;
static IcoC ICC[16]; static int ICCNEXT;
static HBITMAP projIconBm(const wchar_t *dir, int sz) {
    wchar_t p[MAX_PATH]; WIN32_FILE_ATTRIBUTE_DATA fa; int got = 0;
    for (int k = 0; k < 2 && !got; k++) { _snwprintf(p, MAX_PATH, k ? L"%ls\\icon.ico" : L"%ls\\icon.png", dir); p[MAX_PATH - 1] = 0; got = GetFileAttributesExW(p, GetFileExInfoStandard, &fa) && !(fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY); }
    if (!got) return NULL;
    for (int i = 0; i < 16; i++) if (ICC[i].bm && ICC[i].sz == sz && !_wcsicmp(ICC[i].dir, dir)) { if (!CompareFileTime(&ICC[i].mt, &fa.ftLastWriteTime)) return ICC[i].bm; DeleteObject(ICC[i].bm); ICC[i].bm = NULL; }
    unsigned char *px = wicSquare(p, sz, 1); if (!px) return NULL;
    BITMAPINFO bi; ZeroMemory(&bi, sizeof bi); bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = sz; bi.bmiHeader.biHeight = -sz; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void *bits = NULL; HBITMAP bm = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (bm && bits) memcpy(bits, px, (size_t)sz * sz * 4); free(px); if (!bm) return NULL;
    IcoC *c = &ICC[ICCNEXT]; ICCNEXT = (ICCNEXT + 1) % 16; if (c->bm) DeleteObject(c->bm);
    wcsncpy(c->dir, dir, MAX_PATH - 1); c->dir[MAX_PATH - 1] = 0; c->sz = sz; c->mt = fa.ftLastWriteTime; c->bm = bm; return bm;
}
static int projIconDraw(HDC dc, const wchar_t *dir, int x, int y, int sz) {   /* 1 = 그림 · 0 = 없음 (머리글자로) */
    if (!dir || !dir[0]) return 0; HBITMAP bm = projIconBm(dir, sz); if (!bm) return 0;
    HDC m = CreateCompatibleDC(dc); HGDIOBJ o = SelectObject(m, bm); BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    GdiAlphaBlend(dc, x, y, sz, sz, m, 0, 0, sz, sz, bf); SelectObject(m, o); DeleteDC(m); return 1;
}
/* 아이콘 바꾸기: 고른 그림 → 프로젝트의 icon.png (256 · APK · HTML 파비콘 · Dev. 표시) + icon.ico (256 · 48 · 32 · 16 · EXE) */
static int projIconMake(const wchar_t *dir, const wchar_t *src) {
    static const int SZ[4] = {256, 48, 32, 16}; unsigned char *im[4] = {0}; int ok = 1;
    for (int i = 0; i < 4; i++) if (!(im[i] = wicSquare(src, SZ[i], 0))) ok = 0;
    wchar_t p[MAX_PATH];
    if (ok) { _snwprintf(p, MAX_PATH, L"%ls\\icon.png", dir); p[MAX_PATH - 1] = 0; ok = wicSavePng(p, im[0], 256, 256); }
    if (ok) { _snwprintf(p, MAX_PATH, L"%ls\\icon.ico", dir); p[MAX_PATH - 1] = 0; ok = icoSave(p, im, SZ, 4); }
    for (int i = 0; i < 4; i++) free(im[i]);
    return ok;
}
static void cmdProjIcon(const wchar_t *dir) {
    if (!dir || !dir[0]) return;
    wchar_t f[MAX_PATH] = L"", flt[160]; _snwprintf(flt, 160, L"%ls%lc*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.ico%lc", T(S_PICON_PICK), 0, 0); flt[159] = 0;
    OPENFILENAMEW of; ZeroMemory(&of, sizeof of); of.lStructSize = sizeof of; of.hwndOwner = hMain; of.lpstrFilter = flt; of.lpstrFile = f; of.nMaxFile = MAX_PATH; of.lpstrInitialDir = dir; of.lpstrTitle = T(S_PICON); of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&of)) return;
    if (projIconMake(dir, f)) { logLine(L"%ls", T(S_PICON_SET)); status(L"%ls", T(S_PICON_SET)); if (PROJ[0] && !_wcsicmp(dir, PROJ)) treeReload(); }
    else msgf(MB_ICONERROR, T(S_PICON_FAIL), f);
    InvalidateRect(hMain, NULL, TRUE); if (hWel) InvalidateRect(hWel, NULL, FALSE);
}
/* 닫은 탭 (파일 → 닫은 탭 다시 열기 · Ctrl+Shift+T) */
static wchar_t CLOSED[16][MAX_PATH]; static int NCLOSED;
static void closedPush(int i) {
    if (DOCS[i].kind == 3 || DOCS[i].ro) return;
    if (NCLOSED == 16) { memmove(CLOSED, CLOSED + 1, sizeof CLOSED[0] * 15); NCLOSED--; }
    wcscpy(CLOSED[NCLOSED++], DOCS[i].path);
}
static void closeDoc(int i) {
    if (i < 0 || i >= NDOCS) return;
    if (i == CURD) docStash();
    if (!askSaveDoc(i)) return;
    if (RUNTAB[0] && !_wcsicmp(DOCS[i].path, RUNTAB)) cmdStop();   /* 실행 창을 닫음 = 게임도 끔 */
    closedPush(i);
    free(DOCS[i].text); memmove(DOCS + i, DOCS + i + 1, sizeof(Doc) * (NDOCS - i - 1)); NDOCS--;
    int nx = CURD == i ? (i < NDOCS ? i : NDOCS - 1) : CURD > i ? CURD - 1 : CURD;
    CURD = -1; docShow(nx);
}
static void closeAll(void) { if (RUNTAB[0]) cmdStop(); for (int i = 0; i < NDOCS; i++) free(DOCS[i].text); NDOCS = 0; CURD = -1; docShow(-1); }
static int findDoc(const wchar_t *p) { for (int i = 0; i < NDOCS; i++) if (!_wcsicmp(DOCS[i].path, p)) return i; return -1; }
static int openFile0(const wchar_t *p, int ro);
/* .jbx (사용자 라이브러리 묶음 "JBLX") → 읽기 전용 설명서 (마크다운): 안내 한 줄 → lore.md (설명서 본문 · jdh lib build 가 폴더의 lore.md 를 doc/lore.md 로 넣음)
   → doc/ 의 다른 장 (.md 는 그대로 · 그 밖은 ``` 안에) → 맨 끝에 선언 jdl.json (```json) */
static void jbxCat(char **o, size_t *n, size_t *cap, const char *s, size_t k) {
    if (*n + k + 1 > *cap) { *cap = (*n + k + 1) * 2; *o = realloc(*o, *cap); }
    memcpy(*o + *n, s, k); *n += k; (*o)[*n] = 0;
}
static char *jbxDocA(const wchar_t *path, const char *b, DWORD len) {
    const unsigned char *u = (const unsigned char *)b;
    if (len < 8 || memcmp(b, "JBLX", 4)) return NULL;
    #define JBX32(q) ((DWORD)(q)[0] | ((DWORD)(q)[1] << 8) | ((DWORD)(q)[2] << 16) | ((DWORD)(q)[3] << 24))
    #define CATS(s_) jbxCat(&out, &on, &cap, (s_), strlen(s_))
    DWORD cnt = JBX32(u + 4); if (cnt > 4096) return NULL;
    char *out = NULL; size_t on = 0, cap = 0; char h[MAX_PATH * 3 + 128]; int lore = 0;
    wchar_t hw[MAX_PATH + 96]; _snwprintf(hw, MAX_PATH + 96, T(S_JBXDOC), baseName(path)); hw[MAX_PATH + 95] = 0;
    WideCharToMultiByte(CP_UTF8, 0, hw, -1, h, sizeof h, NULL, NULL); CATS(h); CATS("\n");
    for (int pass = 0; pass < 3; pass++) {   /* 0 = doc/lore.md · 1 = 나머지 doc/ · 2 = jdl.json */
        DWORD q = 8;
        for (DWORD i = 0; i < cnt; i++) {
            if (q + 4 > len) return free(out), NULL;
            DWORD nl = JBX32(u + q); if (nl > 1024 || q + 4 + nl + 4 > len) return free(out), NULL;
            const char *nm = b + q + 4; DWORD sz = JBX32(u + q + 4 + nl); const char *d = b + q + 8 + nl;
            if (sz > len - (q + 8 + nl)) return free(out), NULL;
            q += 8 + nl + sz;
            int isJdl = nl == 8 && !memcmp(nm, "jdl.json", 8), isLore = nl == 11 && !memcmp(nm, "doc/lore.md", 11), isDoc = nl > 4 && !memcmp(nm, "doc/", 4);
            if (!(pass == 0 ? isLore : pass == 1 ? isDoc && !isLore : isJdl)) continue;
            int md = nl > 3 && !memcmp(nm + nl - 3, ".md", 3);
            if (pass == 0) { lore = 1; CATS("\n"); }
            else {
                int sl = _snprintf(h, sizeof h, "\n---\n\n## %.*s\n\n", (int)nl, nm); if (sl > 0) jbxCat(&out, &on, &cap, h, (size_t)sl);
                if (!md) CATS(isJdl ? "```json\n" : "```\n");
            }
            jbxCat(&out, &on, &cap, d, sz); if (sz && d[sz - 1] != '\n') CATS("\n");
            if (pass > 0 && !md) CATS("```\n");
        }
        if (pass == 0 && !lore) CATS("\n_(lore.md 없음)_\n");
    }
    #undef CATS
    #undef JBX32
    return out;
}
static int openFile(const wchar_t *p, int ro) { int n0 = NDOCS; int k = openFile0(p, ro); if (k >= 0 && NDOCS > n0) plFire(JDH_EV_OPEN, p); return k; }   /* 새 탭이면 플러그인에 알림 */
static int openFile0(const wchar_t *p, int ro) {
    int k = findDoc(p); if (k >= 0) { if (k != CURD) { docStash(); docShow(k); } return k; }
    int kind = mediaKind(p);
    char *b = NULL; DWORD n = 0; int enc = EN_U8;
    if (!kind) {   /* 이름이 아니라 내용으로: 글자 파일이면 무엇이든 */
        WIN32_FILE_ATTRIBUTE_DATA fa; int big = GetFileAttributesExW(p, GetFileExInfoStandard, &fa) && (fa.nFileSizeHigh || fa.nFileSizeLow > 32u << 20);
        if (!big) { b = readFileA(p, &n); if (!b) { msgf(MB_ICONERROR, T(S_FAILFILE), p); return -1; } if (!extIs(p, L".jbx")) enc = fileEnc((unsigned char *)b, n); }
        if (big || enc < 0) { free(b); wchar_t m[MAX_PATH + 96]; _snwprintf(m, MAX_PATH + 96, T(big ? S_TOOBIG : S_BINARY), baseName(p)); m[MAX_PATH + 95] = 0; status(L"%ls", m); return -1; }
    }
    if (NDOCS >= MAXDOC) closeDoc(0);
    if (kind) {   /* 그림 · 소리: 글자 없이 읽기 전용 탭 */
        docStash();
        Doc *d = &DOCS[NDOCS]; ZeroMemory(d, sizeof *d);
        wcsncpy(d->path, p, MAX_PATH - 1); d->ro = 1; d->kind = kind;
        NDOCS++; tabLabel(NDOCS - 1); docShow(NDOCS - 1);
        return NDOCS - 1;
    }
    if (extIs(p, L".jbx")) { char *t = jbxDocA(p, b, n); free(b); if (!t) { msgf(MB_ICONERROR, T(S_FAILFILE), p); return -1; } b = t; n = (DWORD)strlen(t); ro = 1; }
    docStash();
    Doc *d = &DOCS[NDOCS]; ZeroMemory(d, sizeof *d);
    wcsncpy(d->path, p, MAX_PATH - 1); d->text = fileToEdit(b, n, enc); d->enc = (char)enc; d->crlf = (char)fileCrlf(b, n, enc); d->ro = ro; free(b);
    NDOCS++; tabLabel(NDOCS - 1); docShow(NDOCS - 1);
    return NDOCS - 1;
}
static void gotoLine(int line) {   /* 1 부터 */
    int c = (int)SendMessageW(hEdit, EM_LINEINDEX, line > 0 ? line - 1 : 0, 0); if (c < 0) return;
    int e = c + (int)SendMessageW(hEdit, EM_LINELENGTH, c, 0);
    CHARRANGE cr = {c, e}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr); SendMessageW(hEdit, EM_SCROLLCARET, 0, 0); SetFocus(hEdit);
}

/* ================= 탐색기 ================= */
/* 다시 읽을 때 펼친 폴더를 그대로 (처음 = 최상위 폴더만 펼침) */
static wchar_t **TOPEN; static int NTOPEN, TKEEP;
static int treeWantOpen(const wchar_t *full, int depth) {
    if (!TKEEP) return depth == 0;
    for (int i = 0; i < NTOPEN; i++) if (!_wcsicmp(TOPEN[i], full)) return 1;
    return 0;
}
static void treeSaveOpen(HTREEITEM it) {
    for (; it; it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)it)) {
        TVITEMW tv; tv.mask = TVIF_PARAM | TVIF_STATE; tv.stateMask = TVIS_EXPANDED; tv.hItem = it; SendMessageW(hTree, TVM_GETITEMW, 0, (LPARAM)&tv);
        if (tv.lParam >= 0 && tv.lParam < NTP && (tv.state & TVIS_EXPANDED)) { TOPEN = realloc(TOPEN, sizeof(wchar_t*) * (NTOPEN + 1)); TOPEN[NTOPEN++] = _wcsdup(TPATHS[tv.lParam]); }
        treeSaveOpen((HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_CHILD, (LPARAM)it));
    }
}
static void treeOpenAlso(const wchar_t *dir) { TOPEN = realloc(TOPEN, sizeof(wchar_t*) * (NTOPEN + 1)); TOPEN[NTOPEN++] = _wcsdup(dir); }
static void treeAdd(HTREEITEM parent, const wchar_t *dir, int depth) {
    if (depth > 12) return;
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir); pat[MAX_PATH - 1] = 0;
    for (int pass = 0; pass < 2; pass++) {   /* 폴더 먼저 */
        WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd); if (h == INVALID_HANDLE_VALUE) return;
        do {
            if (fd.cFileName[0] == L'.') continue;
            int isd = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (isd != (pass == 0)) continue;
            if (isd && depth == 0 && !_wcsicmp(fd.cFileName, L"build")) continue;   /* 만들어진 파일 */
            wchar_t full[MAX_PATH]; _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName); full[MAX_PATH - 1] = 0;
            TPATHS = realloc(TPATHS, sizeof(wchar_t*) * (NTP + 1)); TPATHS[NTP] = _wcsdup(full);
            TISDIR = realloc(TISDIR, NTP + 1); TISDIR[NTP] = (char)isd;
            TVINSERTSTRUCTW ti; ZeroMemory(&ti, sizeof ti); ti.hParent = parent; ti.hInsertAfter = TVI_LAST;
            ti.item.mask = TVIF_TEXT | TVIF_PARAM; ti.item.pszText = fd.cFileName; ti.item.lParam = NTP++;
            HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_INSERTITEMW, 0, (LPARAM)&ti);
            if (isd) { treeAdd(it, full, depth + 1); if (treeWantOpen(full, depth)) SendMessageW(hTree, TVM_EXPAND, TVE_EXPAND, (LPARAM)it); }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}
static void findDocs(void) {   /* 내장 설명서: NATDIR\docs\<언어>\*.jbl (없으면 ko) */
    NDOC = 0; wchar_t dir[MAX_PATH], pat[MAX_PATH];
    _snwprintf(dir, MAX_PATH, L"%ls\\docs\\%ls", NATDIR, LANGCODE[LANG]); dir[MAX_PATH - 1] = 0;
    if (!dirExists(dir)) { _snwprintf(dir, MAX_PATH, L"%ls\\docs\\ko", NATDIR); dir[MAX_PATH - 1] = 0; }
    static const wchar_t *ORDER[] = {L"jawbreaker.jbl", L"Zerver.jbl", L"Store.jbl", L"Locmitt.jbl", L"DisPlayer.jbl", L"obJector.jbl", L"colliders.jbl", L"Canvas.jbl", L"Magellan.jbl", L"soundMaster.jbl", L"mozzarella.jbl", L"SeongBin.jbl", L"YunMint.jbl", L"jook.jbl", L"Terra.jbl", L"wakppuBall.jbl", L"Fluwery.jbl", L"SteamFunk.jbl", L"GLManager.jbl", L"KefRame.jbl", L"PageJaw.jbl", L"optix.jbl", NULL};
    for (int i = 0; ORDER[i] && NDOC < 32; i++) { _snwprintf(pat, MAX_PATH, L"%ls\\%ls", dir, ORDER[i]); pat[MAX_PATH - 1] = 0; if (fileExists(pat)) wcscpy(DOCP[NDOC++], pat); }
    plDocsAdd();   /* 플러그인이 넣은 쪽 */
}
static void treeReload(void) {
    SendMessageW(hTree, WM_SETREDRAW, FALSE, 0);
    TKEEP = NTP > 0 && PROJ[0] && !_wcsnicmp(TPATHS[0], PROJ, wcslen(PROJ));   /* 같은 프로젝트를 다시 읽음 */
    if (TKEEP) treeSaveOpen((HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_ROOT, 0));
    SendMessageW(hTree, TVM_SELECTITEM, TVGN_CARET, 0);   /* 고른 줄을 먼저 풂 (지우는 동안 옆 줄로 옮겨 가지 않게) */
    SendMessageW(hTree, TVM_DELETEITEM, 0, (LPARAM)TVI_ROOT);
    for (int i = 0; i < NTP; i++) free(TPATHS[i]); free(TPATHS); TPATHS = NULL; free(TISDIR); TISDIR = NULL; NTP = 0;
    if (PROJ[0]) treeAdd(TVI_ROOT, PROJ, 0);
    for (int i = 0; i < NTOPEN; i++) free(TOPEN[i]); free(TOPEN); TOPEN = NULL; NTOPEN = 0; TKEEP = 0;
    if (NDOC) {
        TVINSERTSTRUCTW ti; ZeroMemory(&ti, sizeof ti); ti.hParent = TVI_ROOT; ti.hInsertAfter = TVI_LAST;
        ti.item.mask = TVIF_TEXT | TVIF_PARAM; ti.item.pszText = (wchar_t*)T(S_DOCS); ti.item.lParam = LP_DOCROOT;
        HTREEITEM r = (HTREEITEM)SendMessageW(hTree, TVM_INSERTITEMW, 0, (LPARAM)&ti);
        for (int i = 0; i < NDOC; i++) { ti.hParent = r; ti.item.pszText = (wchar_t*)baseName(DOCP[i]); ti.item.lParam = -(i + 1); SendMessageW(hTree, TVM_INSERTITEMW, 0, (LPARAM)&ti); }
        if (!PROJ[0]) SendMessageW(hTree, TVM_EXPAND, TVE_EXPAND, (LPARAM)r);
    }
    SendMessageW(hTree, WM_SETREDRAW, TRUE, 0);
    DSSIG = dsSig();   /* 폴더 새로고침이 방금 읽은 것을 다시 읽지 않게 */
}
static void rememberProj(void) {
    wchar_t app[MAX_PATH], p[MAX_PATH]; DWORD an = GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH); if (!an || an >= MAX_PATH - 40) return;
    _snwprintf(p, MAX_PATH, L"%ls\\JDH", app); CreateDirectoryW(p, NULL);
    _snwprintf(p, MAX_PATH, L"%ls\\JDH\\dev-last.txt", app); p[MAX_PATH - 1] = 0;
    char u8[MAX_PATH * 4]; int n = WideCharToMultiByte(CP_UTF8, 0, PROJ, -1, u8, sizeof u8, NULL, NULL); if (n > 0) writeFileA(p, u8, (DWORD)n - 1);
}
static void enableButtons(void) {
    int run = childProc != NULL, p = PROJ[0] != 0;
    EnableWindow(hBtn[B_CHECK], p && !run); EnableWindow(hBtn[B_RUN], p && !run); EnableWindow(hBtn[B_DEBUG], p && !run); EnableWindow(hBtn[B_STOP], run); EnableWindow(hBtn[B_SHELL], p);
    EnableWindow(hBtn[B_ADDFILE], p); EnableWindow(hBtn[B_ADDDIR], p); EnableWindow(hBtn[B_RENAMEB], p); EnableWindow(hBtn[B_DELB], p); EnableWindow(hBtn[B_MOREB], p);
}
static int openProject(const wchar_t *dir) {
    wchar_t full[MAX_PATH], jbs[MAX_PATH];
    if (!GetFullPathNameW(dir, MAX_PATH, full, NULL)) return 0;
    size_t L = wcslen(full); while (L > 3 && full[L - 1] == L'\\') full[--L] = 0;
    _snwprintf(jbs, MAX_PATH, L"%ls\\project.jbs", full); jbs[MAX_PATH - 1] = 0;
    if (!fileExists(jbs)) { msgf(MB_ICONWARNING, L"%ls", T(S_NOTPROJ)); return 0; }
    if (!askSaveAll()) return 0;
    closeAll();
    if (SOLO) { SOLO = 0; EXPL = 1; LOGV = 1; HIDEP[JDH_PANE_STRIP] = 0; }   /* 프로젝트를 열면 순정 편집기 모드는 끝 (왼쪽 줄 · 로그 다시) */
    wcscpy(PROJ, full); treeReload(); rememberProj(); recentAdd(PROJ); btnTexts(); showWelcome(0); layout();
    /* main 파일: project.jbs 의 "main = …" (없으면 main.jb) */
    wchar_t mainp[MAX_PATH]; _snwprintf(mainp, MAX_PATH, L"%ls\\main.jb", PROJ); mainp[MAX_PATH - 1] = 0;
    DWORD n; char *b = readFileA(jbs, &n);
    if (b) {
        for (char *ln = b; ln && *ln; ) {
            char *nx = strchr(ln, '\n'); if (nx) *nx = 0;
            char *q = ln; while (*q == ' ' || *q == '\t') q++;
            if (!strncmp(q, "main", 4)) { q += 4; while (*q == ' ' || *q == '\t') q++; if (*q == '=') { q++; while (*q == ' ' || *q == '\t') q++;
                char *e = q + strlen(q); while (e > q && (e[-1] == '\r' || e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
                wchar_t wm[MAX_PATH]; int m = MultiByteToWideChar(CP_UTF8, 0, q, -1, wm, MAX_PATH); if (m > 1) { for (wchar_t *c = wm; *c; c++) if (*c == L'/') *c = L'\\'; _snwprintf(mainp, MAX_PATH, L"%ls\\%ls", PROJ, wm); mainp[MAX_PATH - 1] = 0; } } }
            ln = nx ? nx + 1 : NULL;
        }
        free(b);
    }
    if (fileExists(mainp)) openFile(mainp, 0);
    plFire(JDH_EV_PROJECT, PROJ);
    setTitle(); enableButtons();
    return 1;
}
static void closeProject(void) {
    if (!PROJ[0] || !askSaveAll()) return;
    closeAll(); PROJ[0] = 0; treeReload(); btnTexts(); setTitle(); enableButtons(); showWelcome(1);
}
/* 폴더 고르기 = Windows 11 파일 탐색기 모양 (IFileOpenDialog · FOS_PICKFOLDERS) · 안 되면 예전 트리 창 */
static const GUID JB_CLSID_FileOpenDialog = {0xDC1C5A9C, 0xE88A, 0x4DDE, {0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7}};
static const GUID JB_IID_IFileOpenDialog = {0xD57C7288, 0xD4AD, 0x4768, {0xBE, 0x02, 0x9D, 0x96, 0x95, 0x32, 0xD9, 0x60}};
static const GUID JB_IID_IShellItem = {0x43826D1E, 0xE718, 0x42EE, {0xBC, 0x55, 0xA1, 0xE2, 0x61, 0xC3, 0x7B, 0xFE}};
static int pickFolder(wchar_t *out, int n) {   /* 1 = 골랐음 · 0 = 취소 · -1 = 이 창을 못 씀 */
    IFileOpenDialog *d = NULL;
    uiLangApply();
    if (FAILED(CoCreateInstance(&JB_CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &JB_IID_IFileOpenDialog, (void **)&d)) || !d) return -1;
    int r = 0; DWORD fo = 0;
    d->lpVtbl->GetOptions(d, &fo);
    d->lpVtbl->SetOptions(d, fo | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    d->lpVtbl->SetTitle(d, T(S_PICKDIR));
    d->lpVtbl->SetOkButtonLabel(d, T(S_PICKOK)); d->lpVtbl->SetFileNameLabel(d, T(S_PICKLBL));   /* 창 이름 · 단추 · 칸 이름 = JDH 의 언어 (Windows 의 언어가 달라도) */
    if (PROJ[0]) {   /* 지금 프로젝트의 위 폴더에서 시작 */
        wchar_t up[MAX_PATH]; wcsncpy(up, PROJ, MAX_PATH - 1); up[MAX_PATH - 1] = 0;
        wchar_t *sl = wcsrchr(up, L'\\'); if (sl) *sl = 0;
        IShellItem *si = NULL; if (SUCCEEDED(SHCreateItemFromParsingName(up, NULL, &JB_IID_IShellItem, (void **)&si)) && si) { d->lpVtbl->SetFolder(d, si); si->lpVtbl->Release(si); }
    }
    if (SUCCEEDED(d->lpVtbl->Show(d, hMain))) {
        IShellItem *it = NULL;
        if (SUCCEEDED(d->lpVtbl->GetResult(d, &it)) && it) {
            PWSTR p = NULL;
            if (SUCCEEDED(it->lpVtbl->GetDisplayName(it, SIGDN_FILESYSPATH, &p)) && p) { wcsncpy(out, p, n - 1); out[n - 1] = 0; r = 1; CoTaskMemFree(p); }
            it->lpVtbl->Release(it);
        }
    }
    d->lpVtbl->Release(d);
    return r;
}
/* 시험용 (--shots): 폴더 열기 창이 뜨면 화면에서 그림을 떠 「-open」 으로 남기고 취소로 닫음 (창은 모달이라 타이머로) */
static int PF_TICK, PF_SEEN; static HWND PF_DLG;
static void saveScreenOf(HWND hw, const wchar_t *path);
static BOOL CALLBACK pfFind(HWND w, LPARAM lp) { wchar_t c[32]; GetClassNameW(w, c, 32); if (!wcscmp(c, L"#32770") && IsWindowVisible(w)) { *(HWND *)lp = w; return FALSE; } return TRUE; }
static void CALLBACK pfTimer(HWND h, UINT msg, UINT_PTR id, DWORD t) {
    (void)h; (void)msg; (void)t; HWND d = NULL; EnumThreadWindows(GetCurrentThreadId(), pfFind, (LPARAM)&d);
    PF_TICK++;
    if (d) { PF_DLG = d; if (++PF_SEEN == 6) { SetForegroundWindow(d); return; } }
    if (d && PF_SEEN >= 8) {   /* 다 그려질 때까지 4초쯤 기다린 뒤 */
        wchar_t p[MAX_PATH + 24]; _snwprintf(p, MAX_PATH + 24, L"%ls-open-%ls.bmp", SELFOUT, LANGCODE[LANG]); p[MAX_PATH + 23] = 0; saveScreenOf(d, p);
        KillTimer(NULL, id); PostMessageW(d, WM_COMMAND, IDCANCEL, 0); return;
    }
    if (PF_TICK > 60) { KillTimer(NULL, id); if (PF_DLG) PostMessageW(PF_DLG, WM_COMMAND, IDCANCEL, 0); }
}
static void shotPickFolder(void) {   /* 5 개 언어 모두 (창 이름 · 단추 · 칸 이름) */
    int keep = LANG;
    for (int l = 0; l < 5; l++) {
        LANG = l; PF_TICK = PF_SEEN = 0; PF_DLG = NULL; SetTimer(NULL, 0, 500, pfTimer);
        wchar_t fp[MAX_PATH]; int k = pickFolder(fp, MAX_PATH);
        logLine(L"[selftest] open %ls dialog=%d seen=%d", LANGCODE[l], k, PF_SEEN);
    }
    LANG = keep;
}
static void cmdOpen(void) {
    wchar_t fp[MAX_PATH]; int k = pickFolder(fp, MAX_PATH);
    if (k == 1) { openProject(fp); return; }
    if (k == 0) return;
    BROWSEINFOW bi; ZeroMemory(&bi, sizeof bi); bi.hwndOwner = hMain; bi.lpszTitle = T(S_PICKDIR); bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pl = SHBrowseForFolderW(&bi); if (!pl) return;
    wchar_t p[MAX_PATH]; if (SHGetPathFromIDListW(pl, p)) openProject(p);
    CoTaskMemFree(pl);
}

/* ================= 단추 · 메뉴 · 창 (어두운 모양 · 직접 그림) ================= */
/* 단추 모양 (GWLP_USERDATA): 0 보통 · 1 주 (그라데이션) · 2 글자만 · 3 고르기 (꺼짐) · 4 고르기 (켜짐) */
enum { BS_J_PLAIN, BS_J_PRIMARY, BS_J_GHOST, BS_J_SEGOFF, BS_J_SEGON, BS_J_ICON, BS_J_WIDGET, BS_J_CHKOFF, BS_J_CHKON, BS_J_MBAR };   /* MBAR = 메뉴 막대 (파일 · 편집 · 보기 · 설정) */   /* CHK = 체크박스 (네모 + 글자 · 누르면 바뀜) */
#define BS_J_ONBG 0x100   /* 편집기 색 바탕 위 (시작 창 오른쪽) */
static int mbarIsOpen(HWND b);
static void drawBtn(DRAWITEMSTRUCT *d) {
    HDC dc = d->hDC; RECT r = d->rcItem; int w = r.right - r.left, h = r.bottom - r.top;
    int sv = (int)GetWindowLongPtrW(d->hwndItem, GWLP_USERDATA), st = sv & 0xff, dis = (d->itemState & ODS_DISABLED) != 0, dn = (d->itemState & ODS_SELECTED) != 0;
    COLORREF under = (sv & BS_J_ONBG) ? TH.bg : TH.panel;
    fillRect(dc, 0, 0, w, h, under);
    int rad = SC(6);
    if (st == BS_J_PRIMARY) roundRect(dc, 0, 0, w, h, rad, dn ? TH.accent2 : TH.deep, dn ? TH.accent2 : TH.deep);
    else if (st == BS_J_PLAIN || st == BS_J_SEGOFF) roundRect(dc, 0, 0, w, h, rad, dn ? TH.accent2 : under, TH.deep);
    else if (st == BS_J_SEGON) roundRect(dc, 0, 0, w, h, rad, TH.accent2, TH.accent);
    else if (st == BS_J_MBAR) { if (dn || mbarIsOpen(d->hwndItem)) roundRect(dc, 0, 0, w, h, rad, TH.accent2, TH.accent2); }
    else if (dn) roundRect(dc, 0, 0, w, h, rad, TH.accent2, TH.accent2);
    wchar_t t[160]; GetWindowTextW(d->hwndItem, t, 160);
    COLORREF tc = st == BS_J_GHOST ? TH.dim : TH.text; if (st == BS_J_PRIMARY) tc = RGB(255, 255, 255);
    if (dis) tc = mix(TH.panel, TH.text, 80);
    if (st == BS_J_CHKOFF || st == BS_J_CHKON) {   /* 체크박스: 왼쪽 네모 (켜면 강조색 + ✓) · 글자는 왼쪽 맞춤 */
        int bx = SC(2), bs = SC(16), by = (h - bs) / 2;
        roundRect(dc, bx, by, bs, bs, SC(4), st == BS_J_CHKON ? TH.accent : under, st == BS_J_CHKON ? TH.accent : TH.deep);
        if (st == BS_J_CHKON) { POINT ck[] = {{bx + SC(4), by + SC(8)}, {bx + SC(7), by + SC(11)}, {bx + SC(12), by + SC(5)}}; HPEN pn = CreatePen(PS_SOLID, SC(2), RGB(255, 255, 255)); HGDIOBJ op = SelectObject(dc, pn); Polyline(dc, ck, 3); SelectObject(dc, op); DeleteObject(pn); }
        textAt(dc, hFontUI, tc, bx + bs + SC(8), 0, w - bs - SC(10), h, t, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (d->itemState & ODS_FOCUS) { RECT f = {bx + bs + SC(4), SC(2), w - SC(1), h - SC(2)}; DrawFocusRect(dc, &f); }
    }
    else if (st == BS_J_ICON) textAt(dc, hFontIcon, tc, 0, 0, w, h, t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    else if (st == BS_J_WIDGET) {   /* 프로젝트 위젯: 머리글자 네모 · 이름 · ⌄ */
        int sq = SC(20), y0 = (h - sq) / 2;
        if (!projIconDraw(dc, PROJ, SC(6), y0, sq)) {   /* 프로젝트 아이콘 · 없으면 머리글자 */
            roundRect(dc, SC(6), y0, sq, sq, SC(5), TH.accent2, TH.accent2);
            wchar_t ini[3] = {t[0] ? (wchar_t)towupper(t[0]) : L'?', t[0] && t[1] ? (wchar_t)towupper(t[1]) : 0, 0};
            textAt(dc, hFontSmall, TH.text, SC(6), y0, sq, sq, ini, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
        textAt(dc, hFontBold, tc, SC(6) + sq + SC(8), 0, w - sq - SC(34), h, t, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        textAt(dc, hFontSmall, TH.dim, 0, 0, w - SC(8), h, L"⌄", DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    else textAt(dc, hFontUI, tc, 0, 0, w, h, t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
static HWND mkBtn(HWND parent, int id, const wchar_t *text, int style) {
    HWND b = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 10, 10, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SetWindowLongPtrW(b, GWLP_USERDATA, style); SendMessageW(b, WM_SETFONT, (WPARAM)hFontBold, TRUE); return b;
}
/* 메뉴 (☰ · 탐색기 오른쪽 단추) — 어두운 바탕 · 아이콘 · 단축키 */
typedef struct { wchar_t icon[8], text[160], hint[24]; int check, sep, sub; } MItem;
static MItem MIT[96]; static int NMIT;
static void menuAdd(HMENU m, int id, const wchar_t *icon, const wchar_t *text, const wchar_t *hint, int check) {
    if (NMIT >= 96) return; MItem *it = &MIT[NMIT++]; ZeroMemory(it, sizeof *it);
    wcsncpy(it->icon, icon ? icon : L"", 7); wcsncpy(it->text, text, 159); wcsncpy(it->hint, hint ? hint : L"", 23); it->check = check;
    AppendMenuW(m, MF_OWNERDRAW, id, (LPCWSTR)it);
}
static void menuSep(HMENU m) { if (NMIT >= 96) return; MItem *it = &MIT[NMIT++]; ZeroMemory(it, sizeof *it); it->sep = 1; AppendMenuW(m, MF_OWNERDRAW | MF_DISABLED, 0, (LPCWSTR)it); }
static HMENU menuNew(void) { NMIT = 0; HMENU m = CreatePopupMenu(); MENUINFO mi; ZeroMemory(&mi, sizeof mi); mi.cbSize = sizeof mi; mi.fMask = MIM_BACKGROUND; mi.hbrBack = brPanel; SetMenuInfo(m, &mi); return m; }
static void menuMeasure(MEASUREITEMSTRUCT *m) {
    MItem *it = (MItem *)m->itemData; if (!it) return;
    if (it->sep) { m->itemWidth = SC(10); m->itemHeight = SC(11); return; }
    HDC dc = GetDC(hMain); int w = textW(dc, hFontUI, it->text) + (it->hint[0] ? textW(dc, hFontSmall, it->hint) + SC(24) : 0); ReleaseDC(hMain, dc);
    m->itemWidth = SC(40) + w + SC(20); if ((int)m->itemWidth < SC(220)) m->itemWidth = SC(220); m->itemHeight = SC(28);
}
static void menuDraw(DRAWITEMSTRUCT *d) {
    MItem *it = (MItem *)d->itemData; HDC dc = d->hDC; RECT r = d->rcItem; int w = r.right - r.left, h = r.bottom - r.top;
    fillRect(dc, r.left, r.top, w, h, TH.panel); if (!it) return;
    if (it->sep) { fillRect(dc, r.left + SC(8), r.top + h / 2, w - SC(16), 1, TH.panel2); return; }
    if (d->itemState & ODS_SELECTED) roundRect(dc, r.left + SC(4), r.top + SC(1), w - SC(8), h - SC(2), SC(6), TH.accent2, TH.accent2);
    int dis = (d->itemState & (ODS_GRAYED | ODS_DISABLED)) != 0;
    textAt(dc, hFontIcon, dis ? mix(TH.panel, TH.text, 80) : TH.dim, r.left + SC(8), r.top, SC(24), h, it->icon, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    textAt(dc, hFontUI, dis ? mix(TH.panel, TH.text, 80) : TH.text, r.left + SC(40), r.top, w - SC(52), h, it->text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (it->hint[0]) textAt(dc, hFontSmall, TH.dim, r.left, r.top, w - SC(12), h, it->hint, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    if (it->check) { /* 아이콘 칸이 비면 왼쪽에, 아니면 단축키 왼쪽에 (겹치지 않게) */
        if (!it->icon[0]) textAt(dc, hFontBold, TH.accent, r.left + SC(8), r.top, SC(24), h, L"✓", DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        else { int hw = 0; if (it->hint[0]) { hw = textW(dc, hFontSmall, it->hint) + SC(10); }
            textAt(dc, hFontBold, TH.accent, r.left, r.top, w - SC(12) - hw, h, L"✓", DT_RIGHT | DT_VCENTER | DT_SINGLELINE); }
    }
    if (it->sub) {   /* 하위 메뉴 화살표: 우리 색으로 그리고 시스템 (검은) 화살표는 가림 */
        textAt(dc, hFontBold, dis ? mix(TH.panel, TH.text, 80) : TH.dim, r.left, r.top, w - SC(12), h, L"\u203a", DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom); }
}
/* ----- 작은 창 (설정 · APK · 이름 입력) ----- */
typedef struct { int done, result; int (*onCmd)(HWND d, int id, int code); } DlgCtx;
static LRESULT CALLBACK DlgProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    DlgCtx *c = (DlgCtx *)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (msg) {
    case WM_CTLCOLORSTATIC: { HDC dc = (HDC)wp; LONG_PTR k = GetWindowLongPtrW((HWND)lp, GWLP_USERDATA); SetBkColor(dc, TH.panel); SetTextColor(dc, k == 1 ? TH.dim : k == 2 ? CR_RED : k == 3 ? CR_MINT : TH.text); return (LRESULT)brPanel; }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: { HDC dc = (HDC)wp; SetBkColor(dc, TH.bg); SetTextColor(dc, TH.text); return (LRESULT)brBg; }
    case WM_DRAWITEM: if (((DRAWITEMSTRUCT *)lp)->CtlType == ODT_BUTTON) { drawBtn((DRAWITEMSTRUCT *)lp); return TRUE; } break;
    case WM_ERASEBKGND: { RECT r; GetClientRect(h, &r); FillRect((HDC)wp, &r, brPanel); return 1; }
    case WM_COMMAND:
        if (c && c->onCmd && c->onCmd(h, LOWORD(wp), HIWORD(wp))) { c->done = 1; c->result = LOWORD(wp); return 0; }
        if (c && LOWORD(wp) == IDCANCEL) { c->done = 1; c->result = IDCANCEL; }
        return 0;
    case WM_CLOSE: if (c) { c->done = 1; c->result = IDCANCEL; } return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static HWND dlgNew(const wchar_t *title, int w, int h, DlgCtx *c) {
    static int reg; HINSTANCE hi = GetModuleHandleW(NULL);
    if (!reg) { WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = DlgProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"JBDevDlg"; RegisterClassExW(&wc); reg = 1; }
    RECT rr = {0, 0, w, h}; AdjustWindowRectEx(&rr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
    int ww = rr.right - rr.left, hh = rr.bottom - rr.top;
    RECT r; GetWindowRect(hMain, &r);
    HWND d = CreateWindowExW(WS_EX_DLGMODALFRAME, L"JBDevDlg", title, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, r.left + (r.right - r.left - ww) / 2, r.top + (r.bottom - r.top - hh) / 3, ww, hh, hMain, NULL, hi, NULL);
    SetWindowLongPtrW(d, GWLP_USERDATA, (LONG_PTR)c); darkTitle(d); return d;
}
/* kind: 0 글자 · 1 흐림 · 2 빨강 · 3 민트 */
static HWND dlgLabel(HWND d, int x, int y, int w, int h, const wchar_t *t, int kind) {
    HWND s = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE | SS_NOPREFIX, x, y, w, h, d, NULL, GetModuleHandleW(NULL), NULL);
    SetWindowLongPtrW(s, GWLP_USERDATA, kind); SendMessageW(s, WM_SETFONT, (WPARAM)(kind == 1 ? hFontSmall : hFontUI), TRUE); return s;
}
static int textH(HFONT f, int w, const wchar_t *t) {   /* 너비 w 에서 줄바꿈한 글의 높이 (잘리지 않게 칸 높이를 정함) */
    HDC dc = GetDC(hMain); HGDIOBJ o = SelectObject(dc, f); RECT r = {0, 0, w, 0};
    DrawTextW(dc, t, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX); SelectObject(dc, o); ReleaseDC(hMain, dc); return r.bottom + SC(2);
}
static int dlgLabelFit(HWND d, int x, int y, int w, int minH, const wchar_t *t, int kind) {   /* 글 높이에 맞춘 이름표 · 돌려줌 = 높이 */
    int h = textH(kind == 1 ? hFontSmall : hFontUI, w, t); if (h < minH) h = minH;
    dlgLabel(d, x, y, w, h, t, kind); return h;
}
static HWND dlgEdit(HWND d, int id, int x, int y, int w, const wchar_t *t) {
    HWND e = CreateWindowExW(0, L"EDIT", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, x, y, w, SC(30), d, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(e, WM_SETFONT, (WPARAM)hFontUI, TRUE); SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(SC(8), SC(8))); return e;
}
static HWND dlgCombo(HWND d, int id, int x, int y, int w) {
    HWND c = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, x, y, w, SC(260), d, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)hFontUI, TRUE);
    { typedef HRESULT (WINAPI *SetTheme)(HWND, LPCWSTR, LPCWSTR); HMODULE m = LoadLibraryW(L"uxtheme.dll"); SetTheme f = m ? (SetTheme)(void *)GetProcAddress(m, "SetWindowTheme") : NULL; if (f) f(c, themeLight() ? L"CFD" : L"DarkMode_CFD", NULL); }
    return c;
}
static HWND dlgButton(HWND d, int id, int x, int y, int w, int h, const wchar_t *t, int style) { HWND b = mkBtn(d, id, t, style); MoveWindow(b, x, y, w, h, FALSE); return b; }
static void dlgFit(HWND d, int ch) {   /* 안쪽 높이 = ch */
    RECT cr, wr; GetClientRect(d, &cr); GetWindowRect(d, &wr);
    SetWindowPos(d, NULL, 0, 0, wr.right - wr.left, (wr.bottom - wr.top) - cr.bottom + ch, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static int dlgRun(HWND d, DlgCtx *c, HWND focus) {
    EnableWindow(hMain, FALSE); ShowWindow(d, SW_SHOW); if (focus) SetFocus(focus);
    MSG m;
    while (!c->done && GetMessageW(&m, NULL, 0, 0)) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { c->done = 1; c->result = IDCANCEL; break; }
        if (!IsDialogMessageW(d, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    EnableWindow(hMain, TRUE); DestroyWindow(d); SetForegroundWindow(hMain);
    return c->result;
}
/* ----- 이름 입력 ----- */
static wchar_t *inBuf;
static int inCmd(HWND d, int id, int code) { (void)code; if (id == IDOK) { GetDlgItemTextW(d, ID_IN_EDIT, inBuf, MAX_PATH); return 1; } return 0; }
static int inputBox(const wchar_t *title, const wchar_t *init, wchar_t *out) {
    DlgCtx c = {0, 0, inCmd}; int W = SC(440), M = SC(20), LW = SC(64);
    HWND d = dlgNew(title, W, SC(120), &c);
    dlgLabel(d, M, SC(24), LW, SC(20), T(S_NAME), 0);
    HWND ed = dlgEdit(d, ID_IN_EDIT, M + LW, SC(18), W - 2 * M - LW, init);
    dlgButton(d, IDCANCEL, W - M - SC(88) * 2 - SC(8), SC(66), SC(88), SC(30), T(S_CANCELB), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(88), SC(66), SC(88), SC(30), T(S_OKB), BS_J_PRIMARY);
    dlgFit(d, SC(66) + SC(30) + SC(16));
    SendMessageW(ed, EM_SETSEL, 0, -1); const wchar_t *dot = wcsrchr(init, L'.'); if (dot && dot != init) SendMessageW(ed, EM_SETSEL, 0, dot - init);
    inBuf = out; out[0] = 0;
    return dlgRun(d, &c, ed) == IDOK && out[0];
}
/* ----- 새 파일 (이름 + 유형) — 유형을 고르면 이름 칸의 확장자가 바뀜 · 확장자 없이 쓰면 고른 유형의 확장자 (웹 판 #extype 과 같은 목록) ----- */
static const struct { const wchar_t *ext; int tr; const wchar_t *name; } FTYPE[] = {
    {L".jb", -1, L"JawBreaker"}, {L".jbl", S_FT_LIB, NULL}, {L".c", -1, L"C"}, {L".cpp", -1, L"C++"}, {L".h", S_FT_HDR, NULL}, {L".cs", -1, L"C#"},
    {L".js", -1, L"JavaScript"}, {L".ts", -1, L"TypeScript"}, {L".py", -1, L"Python"}, {L".php", -1, L"PHP"}, {L".json", -1, L"JSON"}, {L".txt", S_FT_TXT, NULL}, {L".md", -1, L"Markdown"}, {L".bat", S_FT_BAT, NULL}};
#define NFTYPE ((int)(sizeof FTYPE / sizeof *FTYPE))
static int nfType;
static void nfSetExt(HWND d) {
    wchar_t b[MAX_PATH]; GetDlgItemTextW(d, ID_IN_EDIT, b, MAX_PATH);
    int k = (int)SendDlgItemMessageW(d, ID_IN_TYPE, CB_GETCURSEL, 0, 0); if (k < 0 || k >= NFTYPE) return;
    wchar_t *dot = wcsrchr(b, L'.'); if (dot && dot != b) *dot = 0;
    if (!b[0]) wcscpy(b, L"new");
    if (wcslen(b) + wcslen(FTYPE[k].ext) < MAX_PATH) wcscat(b, FTYPE[k].ext);
    SetDlgItemTextW(d, ID_IN_EDIT, b);
    dot = wcsrchr(b, L'.'); SendDlgItemMessageW(d, ID_IN_EDIT, EM_SETSEL, 0, dot ? dot - b : -1);
}
static int nfCmd(HWND d, int id, int code) {
    if (id == ID_IN_TYPE && code == CBN_SELCHANGE) { nfSetExt(d); SetFocus(GetDlgItem(d, ID_IN_EDIT)); return 0; }
    if (id == IDOK) { GetDlgItemTextW(d, ID_IN_EDIT, inBuf, MAX_PATH); nfType = (int)SendDlgItemMessageW(d, ID_IN_TYPE, CB_GETCURSEL, 0, 0); return 1; }
    return 0;
}
static HWND buildNewFile(DlgCtx *c, int def, HWND *edOut) {
    int W = SC(440), M = SC(20), LW = SC(64);
    HWND d = dlgNew(T(S_NEWFILE), W, SC(160), c);
    wchar_t init[64]; _snwprintf(init, 64, L"new%ls", FTYPE[def].ext); init[63] = 0;
    dlgLabel(d, M, SC(24), LW, SC(20), T(S_NAME), 0);
    HWND ed = dlgEdit(d, ID_IN_EDIT, M + LW, SC(18), W - 2 * M - LW, init);
    dlgLabel(d, M, SC(66), LW, SC(20), T(S_FTYPE), 0);
    HWND cb = dlgCombo(d, ID_IN_TYPE, M + LW, SC(60), W - 2 * M - LW);
    for (int i = 0; i < NFTYPE; i++) { wchar_t t[128]; _snwprintf(t, 128, L"%ls (%ls)", FTYPE[i].tr >= 0 ? T(FTYPE[i].tr) : FTYPE[i].name, FTYPE[i].ext); t[127] = 0; SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)t); }
    SendMessageW(cb, CB_SETCURSEL, def, 0);
    dlgButton(d, IDCANCEL, W - M - SC(88) * 2 - SC(8), SC(108), SC(88), SC(30), T(S_CANCELB), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(88), SC(108), SC(88), SC(30), T(S_OKB), BS_J_PRIMARY);
    dlgFit(d, SC(108) + SC(30) + SC(16));
    SendMessageW(ed, EM_SETSEL, 0, 3);
    if (edOut) *edOut = ed;
    return d;
}
static int newFileBox(int def, wchar_t *out) {
    DlgCtx c = {0, 0, nfCmd}; HWND ed = NULL;
    HWND d = buildNewFile(&c, def, &ed);
    inBuf = out; out[0] = 0; nfType = def;
    return dlgRun(d, &c, ed) == IDOK && out[0];
}
static int okName(const wchar_t *n) { if (!n[0] || !wcscmp(n, L".") || !wcscmp(n, L"..")) return 0; for (const wchar_t *c = n; *c; c++) if (wcschr(L"\\/:*?\"<>|", *c)) return 0; return 1; }

/* ================= 탐색기 메뉴 (새 파일 · 새 폴더 · 이름 바꾸기 · 지우기) ================= */
static wchar_t MENUPATH[MAX_PATH];   /* 오른쪽 단추로 누른 항목 ("" = 프로젝트 최상위) */
static void menuDir(wchar_t *dir) { if (!MENUPATH[0]) wcscpy(dir, PROJ); else if (dirExists(MENUPATH)) wcscpy(dir, MENUPATH); else { wcscpy(dir, MENUPATH); wchar_t *s = wcsrchr(dir, L'\\'); if (s) *s = 0; } }
static void cmdNewFile(int folder) {
    if (!PROJ[0]) return;
    wchar_t dir[MAX_PATH], name[MAX_PATH] = L"", full[MAX_PATH]; menuDir(dir);
    if (folder) { if (!inputBox(T(S_NEWDIR), L"", name)) return; }
    else {
        size_t dl = wcslen(dir); int inLib = dl >= 4 && !_wcsicmp(dir + dl - 4, L"\\lib");
        if (!newFileBox(inLib ? 1 : 0, name)) return;
        if (!wcschr(name, L'.') && nfType >= 0 && nfType < NFTYPE && wcslen(name) + wcslen(FTYPE[nfType].ext) < MAX_PATH) wcscat(name, FTYPE[nfType].ext);   /* 확장자 없이 쓰면 고른 유형 */
    }
    if (!okName(name)) { msgf(MB_ICONWARNING, T(S_BADNAME), name); return; }
    _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, name); full[MAX_PATH - 1] = 0;
    if (fileExists(full) || dirExists(full)) { msgf(MB_ICONWARNING, T(S_EXISTS), name); return; }
    int ok;
    if (folder) ok = CreateDirectoryW(full, NULL);
    else { const char *t = ""; const wchar_t *x = wcsrchr(name, L'.');
        char lt[300] = "";
        if (x && !_wcsicmp(x, L".jb")) t = "Use jawbreaker call jaw;\n\nrun{\n    \n}\n";
        else if (x && !_wcsicmp(x, L".jbl")) { char b8[200]; int n8 = WideCharToMultiByte(CP_UTF8, 0, name, (int)(x - name), b8, sizeof b8 - 1, NULL, NULL); b8[n8 > 0 ? n8 : 0] = 0; _snprintf(lt, sizeof lt, "Lib id %s;\nUse jawbreaker call jaw;\n\n", b8); t = lt; }   /* 웹 판 templateFor 와 같음 */
        ok = writeFileA(full, t, (DWORD)strlen(t)); }
    if (!ok) { msgf(MB_ICONERROR, T(S_FAILFILE), full); return; }
    treeOpenAlso(dir); treeReload(); if (!folder) openFile(full, 0);   /* 만든 것이 보이게 그 폴더를 펼침 */
}
/* 파일 · 폴더 옮기기 (이름·이동 · 끌어 놓기 같이 씀) — 열린 탭의 경로도 바꿈 · to 의 폴더가 없으면 만듦 */
static int movePath(const wchar_t *from, const wchar_t *to) {
    if (!wcscmp(from, to)) return 0;
    size_t L = wcslen(from);
    if (!_wcsnicmp(to, from, L) && to[L] == L'\\') { msgf(MB_ICONWARNING, T(S_MOVEIN), baseName(from)); return 0; }
    if (_wcsicmp(from, to) && (fileExists(to) || dirExists(to))) { msgf(MB_ICONWARNING, T(S_EXISTS), baseName(to)); return 0; }
    wchar_t dir[MAX_PATH]; wcscpy(dir, to); { wchar_t *q = wcsrchr(dir, L'\\'); if (q) *q = 0; }
    for (wchar_t *q = dir + wcslen(PROJ) + 1; *q; q++) if (*q == L'\\') { *q = 0; CreateDirectoryW(dir, NULL); *q = L'\\'; }
    CreateDirectoryW(dir, NULL);
    if (!MoveFileW(from, to)) { msgf(MB_ICONERROR, T(S_FAILFILE), from); return 0; }
    for (int i = 0; i < NDOCS; i++) if (!_wcsnicmp(DOCS[i].path, from, L) && (DOCS[i].path[L] == 0 || DOCS[i].path[L] == L'\\')) {
        wchar_t np[MAX_PATH]; _snwprintf(np, MAX_PATH, L"%ls%ls", to, DOCS[i].path + L); np[MAX_PATH - 1] = 0; wcscpy(DOCS[i].path, np); tabLabel(i);
    }
    treeOpenAlso(dir); treeReload(); setTitle();
    status(T(S_MOVED), to + wcslen(PROJ) + 1);
    return 1;
}
/* 이름·이동 (웹 판처럼): 프로젝트 안의 경로를 통째로 고침 — 이름만 바꾸거나 "tools/new.jb" 처럼 다른 폴더로 */
static void cmdRename(void) {
    if (!MENUPATH[0] || !PROJ[0]) return;
    size_t PL = wcslen(PROJ); if (_wcsnicmp(MENUPATH, PROJ, PL) || MENUPATH[PL] != L'\\') return;
    wchar_t rel[MAX_PATH], name[MAX_PATH] = L"", full[MAX_PATH];
    wcscpy(rel, MENUPATH + PL + 1); for (wchar_t *q = rel; *q; q++) if (*q == L'\\') *q = L'/';
    if (!inputBox(T(S_RENAME), rel, name)) return;
    wchar_t *n = name; while (*n == L' ' || *n == L'/' || *n == L'\\') n++;
    size_t nl = wcslen(n); while (nl && (n[nl - 1] == L' ' || n[nl - 1] == L'/' || n[nl - 1] == L'\\')) n[--nl] = 0;
    if (!nl) return;
    _snwprintf(full, MAX_PATH, L"%ls", PROJ); full[MAX_PATH - 1] = 0;
    for (wchar_t *seg = n; seg && *seg; ) {   /* 칸마다 이름 검사 · . 은 건너뜀 · .. 은 거부 */
        wchar_t *e = seg; while (*e && *e != L'/' && *e != L'\\') e++;
        wchar_t c = *e; *e = 0;
        if (!wcscmp(seg, L"..")) { msgf(MB_ICONWARNING, L"%ls", T(S_MOVEOUT)); return; }
        if (wcscmp(seg, L".") && *seg) {
            if (!okName(seg)) { msgf(MB_ICONWARNING, T(S_BADNAME), seg); return; }
            size_t fl = wcslen(full); if (fl + wcslen(seg) + 2 >= MAX_PATH) return;
            full[fl] = L'\\'; wcscpy(full + fl + 1, seg);
        }
        if (!c) break; seg = e + 1;
    }
    if (wcslen(full) <= PL) return;
    movePath(MENUPATH, full);
}
static void cmdDelete(void) {
    if (!MENUPATH[0]) return;
    wchar_t m[MAX_PATH + 64]; _snwprintf(m, MAX_PATH + 64, T(S_ASKDEL), baseName(MENUPATH)); m[MAX_PATH + 63] = 0;
    if (MessageBoxW(hMain, m, L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    size_t L = wcslen(MENUPATH);
    for (int i = NDOCS - 1; i >= 0; i--) if (!_wcsnicmp(DOCS[i].path, MENUPATH, L) && (DOCS[i].path[L] == 0 || DOCS[i].path[L] == L'\\')) { DOCS[i].dirty = 0; closeDoc(i); }
    wchar_t from[MAX_PATH + 2]; ZeroMemory(from, sizeof from); wcscpy(from, MENUPATH);   /* 두 번 0 으로 끝남 */
    SHFILEOPSTRUCTW op; ZeroMemory(&op, sizeof op); op.hwnd = hMain; op.wFunc = FO_DELETE; op.pFrom = from; op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;
    if (SHFileOperationW(&op)) msgf(MB_ICONERROR, T(S_FAILFILE), MENUPATH);
    treeReload();
}
static void treeMenu(void) {
    POINT pt; GetCursorPos(&pt); POINT cp = pt; ScreenToClient(hTree, &cp);
    TVHITTESTINFO ht = {cp, 0, NULL}; HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_HITTEST, 0, (LPARAM)&ht);
    MENUPATH[0] = 0;
    if (it) {
        TVITEMW tv; tv.mask = TVIF_PARAM; tv.hItem = it; SendMessageW(hTree, TVM_GETITEMW, 0, (LPARAM)&tv);
        if (tv.lParam < 0) return;   /* 내장 설명서 */
        if (tv.lParam < NTP) wcscpy(MENUPATH, TPATHS[tv.lParam]);
    }
    if (!PROJ[0]) return;
    HMENU m = menuNew();
    menuAdd(m, ID_M_NEWFILE, L"📄", T(S_NEWFILE), NULL, 0); menuAdd(m, ID_M_NEWDIR, L"📁", T(S_NEWDIR), NULL, 0);
    if (MENUPATH[0]) { menuSep(m); menuAdd(m, ID_M_RENAME, L"✎", T(S_RENAME), NULL, 0); menuAdd(m, ID_M_DELETE, L"🗑", T(S_DELETE), NULL, 0); }
    menuSep(m); menuAdd(m, ID_M_EXPLORE, L"🔎", T(S_EXPLORE), NULL, 0);
    TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hMain, NULL); DestroyMenu(m);
}

/* 프로젝트 창 머리 단추 (웹 판 탐색기 단추와 같은 일 · 0.9.3a): 고른 항목 = 목록에서 선택된 줄 */
static int selPath(void) {   /* MENUPATH = 선택된 파일 · 폴더 (없으면 "" · 0) */
    MENUPATH[0] = 0;
    HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_CARET, 0); if (!it) return 0;
    TVITEMW tv; tv.mask = TVIF_PARAM; tv.hItem = it; SendMessageW(hTree, TVM_GETITEMW, 0, (LPARAM)&tv);
    if (tv.lParam < 0 || tv.lParam >= NTP) return 0;
    wcscpy(MENUPATH, TPATHS[tv.lParam]); return 1;
}
static void selDir(void) { if (!selPath() || !dirExists(MENUPATH)) MENUPATH[0] = 0; }   /* 새 파일 · 불러오기: 선택된 폴더 안 (파일이 선택돼 있으면 최상위 · 웹 판 importDir 와 같음) */
/* 불러오기: 고른 파일들을 선택된 폴더 (없으면 최상위) 에 복사 · .jbx 는 lib/ 로 */
static void cmdImport(void) {
    if (!PROJ[0]) return;
    selDir(); wchar_t dir[MAX_PATH]; menuDir(dir);
    static wchar_t *buf; if (!buf && !(buf = malloc(32768 * sizeof *buf))) return; buf[0] = 0;   /* 처음 불러올 때 잡음 */
    OPENFILENAMEW o; ZeroMemory(&o, sizeof o); o.lStructSize = sizeof o; o.hwndOwner = hMain; o.lpstrFile = buf; o.nMaxFile = 32768;
    o.lpstrFilter = L"*.*\0*.*\0\0"; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    if (!GetOpenFileNameW(&o)) return;
    const wchar_t *first = buf, *p = buf + wcslen(buf) + 1; int multi = *p != 0, n = 0;
    for (const wchar_t *f = multi ? p : first; *f; f += wcslen(f) + 1) {
        wchar_t src[MAX_PATH], dst[MAX_PATH], to[MAX_PATH];
        if (multi) _snwprintf(src, MAX_PATH, L"%ls\\%ls", first, f); else wcsncpy(src, f, MAX_PATH); src[MAX_PATH - 1] = 0;
        const wchar_t *nm = baseName(src), *x = wcsrchr(nm, L'.');
        if (x && !_wcsicmp(x, L".jbx")) { _snwprintf(to, MAX_PATH, L"%ls\\lib", PROJ); to[MAX_PATH - 1] = 0; CreateDirectoryW(to, NULL); } else wcscpy(to, dir);
        _snwprintf(dst, MAX_PATH, L"%ls\\%ls", to, nm); dst[MAX_PATH - 1] = 0;
        if (!_wcsicmp(src, dst)) continue;
        if (fileExists(dst)) { wchar_t m[MAX_PATH + 80]; _snwprintf(m, MAX_PATH + 80, T(S_OVERWRITE), nm); m[MAX_PATH + 79] = 0;
            if (MessageBoxW(hMain, m, L"JawBreaker Dev.", MB_YESNO | MB_ICONQUESTION) != IDYES) continue; }
        if (CopyFileW(src, dst, FALSE)) { n++; treeOpenAlso(to); } else msgf(MB_ICONERROR, T(S_FAILFILE), src);
        if (!multi) break;
    }
    treeReload(); if (n) status(T(S_IMPORTED), n);
}
/* zip 내보내기: 프로젝트 폴더 전체 (최상위 build · 점으로 시작하는 이름 빼고) · 압축 없음 · 이름 UTF-8 */
static int zipWalk(JbpOut *z, const wchar_t *dir, const wchar_t *rel, int depth) {
    if (depth > 32) return 1;
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd); if (h == INVALID_HANDLE_VALUE) return 1;
    int ok = 1;
    do {
        if (fd.cFileName[0] == L'.') continue;
        if (!rel[0] && !_wcsicmp(fd.cFileName, L"build")) continue;
        wchar_t full[MAX_PATH], r2[MAX_PATH];
        _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName); full[MAX_PATH - 1] = 0;
        if (rel[0]) _snwprintf(r2, MAX_PATH, L"%ls/%ls", rel, fd.cFileName); else wcsncpy(r2, fd.cFileName, MAX_PATH); r2[MAX_PATH - 1] = 0;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) ok &= zipWalk(z, full, r2, depth + 1); continue; }
        if (fd.nFileSizeHigh || fd.nFileSizeLow > 256u * 1024 * 1024) { ok = 0; continue; }
        DWORD n; char *b = readFileA(full, &n); if (!b) { ok = 0; continue; }
        char nm[1024]; int k = WideCharToMultiByte(CP_UTF8, 0, r2, -1, nm, sizeof nm, NULL, NULL);
        if (k > 0) jbpAdd(z, nm, (const uint8_t *)b, n); else ok = 0;
        free(b);
    } while (FindNextFileW(h, &fd));
    FindClose(h); return ok;
}
static void cmdZip(void) {
    if (!PROJ[0]) return;
    if (!askSaveAll()) return;
    wchar_t f[MAX_PATH]; _snwprintf(f, MAX_PATH, L"%ls.zip", baseName(PROJ)); f[MAX_PATH - 1] = 0;
    OPENFILENAMEW o; ZeroMemory(&o, sizeof o); o.lStructSize = sizeof o; o.hwndOwner = hMain; o.lpstrFile = f; o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"zip (*.zip)\0*.zip\0\0"; o.lpstrDefExt = L"zip"; o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&o)) return;
    JbpOut z; ZeroMemory(&z, sizeof z);
    int ok = zipWalk(&z, PROJ, L"", 0);
    size_t len; uint8_t *b = jbpEnd(&z, &len);
    if (len > 0xFFFFFFF0u || !writeFileA(f, (const char *)b, (DWORD)len)) { free(b); msgf(MB_ICONERROR, T(S_ZIPFAIL), f); return; }
    free(b); status(T(ok ? S_ZIPPED : S_ZIPPART), f);
}
/* ⋯ : 불러오기 · zip · HTML · EXE · APK · 탐색기에서 열기 (웹 판 탐색기 단추 줄) */
static void moreMenu(void) {
    if (!PROJ[0]) return;
    RECT r; GetWindowRect(hBtn[B_MOREB], &r);
    int run = childProc != NULL;
    HMENU m = menuNew();
    menuAdd(m, ID_M_IMPORT, L"⤓", T(S_IMPORT), NULL, 0); menuAdd(m, ID_M_ZIP, L"⇪", T(S_ZIP), NULL, 0);
    menuSep(m);
    menuAdd(m, ID_C_HTML, L"", T(S_M_HTML), NULL, 0); menuAdd(m, ID_C_EXE, L"", T(S_M_EXE), NULL, 0); menuAdd(m, ID_C_APK, L"", T(S_M_APK), NULL, 0); menuAdd(m, ID_C_CONSOLE, L"", T(S_M_CONSOLE), NULL, 0);
    menuSep(m); menuAdd(m, ID_C_EXPLORE, L"🔎", T(S_EXPLORE), NULL, 0);
    if (run) { EnableMenuItem(m, ID_C_HTML, MF_GRAYED); EnableMenuItem(m, ID_C_EXE, MF_GRAYED); EnableMenuItem(m, ID_C_APK, MF_GRAYED); EnableMenuItem(m, ID_C_CONSOLE, MF_GRAYED); }
    TrackPopupMenu(m, TPM_RIGHTALIGN, r.right, r.bottom, 0, hMain, NULL); DestroyMenu(m);
}

/* ================= 찾기 · 바꾸기 (Ctrl+F · Ctrl+H) ================= */
static FINDREPLACEW FR; static wchar_t frWhat[256], frWith[256];
static void cmdFind(int replace) {
    if (CURD < 0) return;
    if (hFind) { SetFocus(hFind); return; }
    ZeroMemory(&FR, sizeof FR); FR.lStructSize = sizeof FR; FR.hwndOwner = hMain; FR.lpstrFindWhat = frWhat; FR.wFindWhatLen = 256; FR.lpstrReplaceWith = frWith; FR.wReplaceWithLen = 256; FR.Flags = FR_DOWN;
    { CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr); if (cr.cpMax > cr.cpMin && cr.cpMax - cr.cpMin < 255) { TEXTRANGEW tr = {cr, frWhat}; SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr); } }
    hFind = replace && !DOCS[CURD].ro ? ReplaceTextW(&FR) : FindTextW(&FR);
}
static int findNext(DWORD flags) {
    CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    FINDTEXTEXW ft; ft.lpstrText = frWhat;
    if (flags & FR_DOWN) { ft.chrg.cpMin = cr.cpMax; ft.chrg.cpMax = -1; } else { ft.chrg.cpMin = cr.cpMin; ft.chrg.cpMax = 0; }
    DWORD f = (flags & (FR_DOWN | FR_MATCHCASE | FR_WHOLEWORD));
    LRESULT r = SendMessageW(hEdit, EM_FINDTEXTEXW, f, (LPARAM)&ft);
    if (r < 0 && (flags & FR_DOWN)) { ft.chrg.cpMin = 0; ft.chrg.cpMax = -1; r = SendMessageW(hEdit, EM_FINDTEXTEXW, f, (LPARAM)&ft); }   /* 처음부터 다시 */
    if (r < 0) { status(T(S_NOTFOUND), frWhat); return 0; }
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText); SendMessageW(hEdit, EM_SCROLLCARET, 0, 0); return 1;
}
static void onFindMsg(FINDREPLACEW *fr) {
    if (fr->Flags & FR_DIALOGTERM) { hFind = NULL; return; }
    if (CURD < 0) return;
    if (fr->Flags & FR_FINDNEXT) findNext(fr->Flags);
    else if ((fr->Flags & FR_REPLACE) && !DOCS[CURD].ro) {
        CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
        wchar_t cur[256] = L""; if (cr.cpMax > cr.cpMin && cr.cpMax - cr.cpMin < 255) { TEXTRANGEW tr = {cr, cur}; SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr); }
        if ((fr->Flags & FR_MATCHCASE) ? !wcscmp(cur, frWhat) : !_wcsicmp(cur, frWhat)) SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)frWith);
        findNext(fr->Flags | FR_DOWN);
    } else if ((fr->Flags & FR_REPLACEALL) && !DOCS[CURD].ro && frWhat[0]) {
        int n = 0; CHARRANGE z = {0, 0}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&z);
        for (;;) {
            FINDTEXTEXW ft; ft.lpstrText = frWhat; CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr); ft.chrg.cpMin = cr.cpMax; ft.chrg.cpMax = -1;
            if (SendMessageW(hEdit, EM_FINDTEXTEXW, (fr->Flags & (FR_MATCHCASE | FR_WHOLEWORD)) | FR_DOWN, (LPARAM)&ft) < 0) break;
            SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText); SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)frWith);
            if (++n > 100000) break;
        }
        status(T(S_REPLACED), n);
    }
}

/* ================= 자동완성 (Ctrl+Space · 별칭 뒤 '.') ================= */
typedef struct { wchar_t *lib, *label, *kind, *detail, *ins, *doc; } AcItem;
static AcItem *ACI; static int NACI;
static int acShown[400], nAcShown, acStart;   /* 보이는 항목 · 고칠 글자가 시작하는 위치 */
static wchar_t acLib[64];
static wchar_t *acField(wchar_t **p) {   /* \t 로 나뉜 칸 하나 (\\n · \\t · \\\\ 를 풂) */
    wchar_t *s = *p, *o = s, *r = s;
    while (*r && *r != L'\t' && *r != L'\n') { if (*r == L'\\' && r[1]) { r++; *o++ = *r == L'n' ? L'\n' : *r == L't' ? L'\t' : *r; r++; } else *o++ = *r++; }
    wchar_t end = *r; *o = 0; *p = end ? r + 1 : r; if (end == L'\n') *p = r; return s;
}
static void acLoad0(void) {
    wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\ac-%ls.txt", NATDIR, LANGCODE[LANG]); p[MAX_PATH - 1] = 0;
    if (!fileExists(p)) { _snwprintf(p, MAX_PATH, L"%ls\\ac-ko.txt", NATDIR); p[MAX_PATH - 1] = 0; }
    DWORD n; char *b = readFileA(p, &n); if (!b) return;
    int m = MultiByteToWideChar(CP_UTF8, 0, b, (int)n, NULL, 0); wchar_t *w = malloc((m + 1) * sizeof(wchar_t)); MultiByteToWideChar(CP_UTF8, 0, b, (int)n, w, m); w[m] = 0; free(b);
    for (wchar_t *q = w; *q; ) {
        wchar_t *ln = q; while (*q && *q != L'\n') q++; int last = !*q; *q = 0; if (!last) q++;
        if (!*ln) continue;
        wchar_t *c = ln; AcItem it; it.lib = acField(&c); it.label = acField(&c); it.kind = acField(&c); it.detail = acField(&c); it.ins = acField(&c); it.doc = acField(&c);
        { char lb[96], nm[96]; WideCharToMultiByte(CP_UTF8, 0, it.lib, -1, lb, 96, NULL, NULL); WideCharToMultiByte(CP_UTF8, 0, it.label, -1, nm, 96, NULL, NULL);
          if (jbExpIs(lb, nm)) { size_t dl = wcslen(it.detail) + wcslen(T(S_EXP_TAG)) + 8; wchar_t *d2 = malloc(dl * sizeof(wchar_t)); _snwprintf(d2, dl, L"%ls  [%ls]", it.detail, T(S_EXP_TAG)); d2[dl - 1] = 0; it.detail = d2; } }   /* 「시범적 기능」 딱지 */
        ACI = realloc(ACI, sizeof(AcItem) * (NACI + 1)); ACI[NACI++] = it;
    }
    {   /* 앞에 따라 나오는 것: var 뒤 = 형식 · Use 이름 / var 형식 뒤 = call */
        static const wchar_t *TY[8][2] = {{L"int", L"int "}, {L"float", L"float "}, {L"string", L"string "}, {L"bit", L"bit "}, {L"list", L"list "}, {L"compound", L"compound "}, {L"data", L"data "}, {L"matrix", L"matrix[$0] "}};
        static const wchar_t *TOP[][4] = {   /* 블록 밖 줄 처음 (Lite 의 TOP_SNIPS) — @top = .jb · @topl = .jbl */
            {L"@top", L"Use", L"Use $0", L""}, {L"@top", L"var", L"var $0", L""}, {L"@top", L"var public", L"var public $0", L""}, {L"@top", L"run", L"run{\n    $0\n}", L""}, {L"@top", L"func", L"func $0(){\n    \n}", L""}, {L"@top", L"Type", L"Type $0{\n    var \n}", L""},
            {L"@topl", L"Lib", L"Lib id $0;", L""}, {L"@topl", L"Use", L"Use $0", L""}, {L"@topl", L"var", L"var $0", L""}, {L"@topl", L"var public", L"var public $0", L""}, {L"@topl", L"func", L"func $0(){\n    \n}", L""}, {L"@topl", L"Type", L"Type $0{\n    var \n}", L""}};
        int ntop = (int)(sizeof TOP / sizeof *TOP);
        ACI = realloc(ACI, sizeof(AcItem) * (NACI + 10 + ntop));
        for (int i = 0; i < 8; i++) { AcItem it = {L"@type", (wchar_t *)TY[i][0], L"type", L"", (wchar_t *)TY[i][1], L""}; ACI[NACI++] = it; }
        AcItem pb = {L"@typeP", L"public", L"keyword", L"", L"public ", L""}; ACI[NACI++] = pb;
        AcItem c = {L"@call", L"call", L"keyword", L"", L"call ", L""}; ACI[NACI++] = c;
        for (int i = 0; i < ntop; i++) { AcItem it = {(wchar_t *)TOP[i][0], (wchar_t *)TOP[i][1], L"snippet", L"", (wchar_t *)TOP[i][2], L""}; ACI[NACI++] = it; }
    }
}
static void acClose(void) { if (hAc && IsWindowVisible(hAc)) ShowWindow(hAc, SW_HIDE); }
static int acOpen(void) { return hAc && IsWindowVisible(hAc); }
/* Lite 와 같은 규칙: 종류마다 아이콘 · 색 · 정렬 순위 (변수 → 공유 변수 → 함수 → 모듈 → 형식 · 키워드 · 상수 → 스니펫) */
static const struct { const wchar_t *k, *ic; COLORREF c; int rank; } ACK[] = {
    {L"var", L"x", RGB(0x75, 0xbe, 0xff), 0}, {L"param", L"x", RGB(0x75, 0xbe, 0xff), 0}, {L"pub", L"x", RGB(0x4d, 0xe2, 0xb4), 1},
    {L"func", L"\x0192", RGB(0xb1, 0x80, 0xd7), 2}, {L"builtin", L"\x0192", RGB(0xb1, 0x80, 0xd7), 2}, {L"module", L"{}", RGB(0xe2, 0xc0, 0x8d), 3}, {L"lib", L"{}", RGB(0xe2, 0xc0, 0x8d), 3},
    {L"file", L"\x25C6", RGB(0xff, 0x5d, 0x8f), 3}, {L"type", L"T", RGB(0xee, 0x9d, 0x28), 4}, {L"keyword", L"\x25A4", RGB(0x9d, 0x9a, 0xb3), 4}, {L"const", L"\x25C7", RGB(0x6c, 0xb6, 0xff), 4},
    {L"snippet", L"\x2B1A", RGB(0x9d, 0x9a, 0xb3), 5}};
static int acKind(const wchar_t *k) { for (int i = 0; i < (int)(sizeof ACK / sizeof *ACK); i++) if (k && !wcscmp(k, ACK[i].k)) return i; return 9; }
/* 지금 파일 · 프로젝트에서 모은 항목 (목록을 열 때마다 새로): lib "@dyn" = 블록 안 이름 · "@mem" = 점 뒤 멤버 */
static AcItem *ACD; static int NACD, CAPD;
static AcItem *acAt(int i) { return i < NACI ? &ACI[i] : &ACD[i - NACI]; }
static void acDynReset(void) { for (int i = 0; i < NACD; i++) { free(ACD[i].label); free(ACD[i].detail); free(ACD[i].ins); free(ACD[i].doc); } NACD = 0; }
static void acDyn(const wchar_t *lib, const wchar_t *label, const wchar_t *kind, const wchar_t *detail, const wchar_t *ins, const wchar_t *doc) {
    if (!label || !*label || NACD >= 3000) return;
    for (int i = 0; i < NACD; i++) if (!wcscmp(ACD[i].lib, lib) && !wcscmp(ACD[i].label, label)) return;
    if (NACD == CAPD) { CAPD = CAPD ? CAPD * 2 : 64; ACD = realloc(ACD, sizeof(AcItem) * CAPD); }
    AcItem it = {(wchar_t *)lib, _wcsdup(label), (wchar_t *)kind, _wcsdup(detail ? detail : L""), _wcsdup(ins ? ins : label), _wcsdup(doc ? doc : L"")}; ACD[NACD++] = it;
}
static int acIsW(wchar_t c) { return iswalnum(c) || c == L'_'; }
/* 주석 → 빈칸 · (keepStr 가 0 이면) 문자열 안 → 빈칸 (따옴표는 남김) */
static wchar_t *acStrip(const wchar_t *w, int L, int keepStr) {
    wchar_t *t = malloc((L + 1) * sizeof(wchar_t)); int lc = 0, bc = 0, st = 0;
    for (int i = 0; i < L; i++) {
        wchar_t c = w[i]; t[i] = c;
        if (lc) { if (c == L'\r' || c == L'\n') lc = 0; else t[i] = L' '; continue; }
        if (bc) { if (c == L'*' && i + 1 < L && w[i + 1] == L'/') { t[i] = t[i + 1] = L' '; i++; bc = 0; } else if (c != L'\r' && c != L'\n') t[i] = L' '; continue; }
        if (st) { if (c == L'\\' && i + 1 < L && w[i + 1] != L'\r') { if (!keepStr) t[i] = L' '; t[i + 1] = keepStr ? w[i + 1] : L' '; i++; continue; } if (c == L'"' || c == L'\r' || c == L'\n') { st = 0; continue; } if (!keepStr) t[i] = L' '; continue; }
        if (c == L'/' && i + 1 < L && w[i + 1] == L'/') { lc = 1; t[i] = L' '; continue; }
        if (c == L'/' && i + 1 < L && w[i + 1] == L'*') { bc = 1; t[i] = L' '; continue; }
        if (c == L'"') st = 1;
    }
    t[L] = 0; return t;
}
/* 커서 앞까지: 블록 깊이 · 문자열 안 · 주석 안 */
static void acScanPos(const wchar_t *v, int pos, int *depth, int *inStr, int *com) {
    int d = 0, s = 0, lc = 0, bc = 0;
    for (int i = 0; i < pos; i++) {
        wchar_t c = v[i];
        if (lc) { if (c == L'\r' || c == L'\n') lc = 0; continue; }
        if (bc) { if (c == L'*' && v[i + 1] == L'/') { bc = 0; i++; } continue; }
        if (s) { if (c == L'\\') { i++; continue; } if (c == L'"' || c == L'\r' || c == L'\n') s = 0; continue; }
        if (c == L'/' && v[i + 1] == L'/') { lc = 1; i++; continue; }
        if (c == L'/' && v[i + 1] == L'*') { bc = 1; i++; continue; }
        if (c == L'"') { s = 1; continue; }
        if (c == L'{') d++; else if (c == L'}' && d > 0) d--;
    }
    *depth = d; *inStr = s; *com = lc || bc;
}
static int acWs(const wchar_t *t, int *i) { int a = *i; while (t[*i] == L' ' || t[*i] == L'\t' || t[*i] == L'\r' || t[*i] == L'\n') (*i)++; return *i - a; }
static int acId(const wchar_t *t, int *i, wchar_t *out, int cap) { int a = *i; while (acIsW(t[*i])) (*i)++; int n = *i - a; if (out) { int m = n < cap - 1 ? n : cap - 1; wcsncpy(out, t + a, m); out[m] = 0; } return n; }
static int acAtKw(const wchar_t *t, int i, const wchar_t *kw) { int n = (int)wcslen(kw); return (i == 0 || !acIsW(t[i - 1])) && !wcsncmp(t + i, kw, n) && !acIsW(t[i + n]); }
/* 라이브러리 이름을 내장 목록의 표기로 (objector → obJector) — 엔진은 대소문자를 가림 · 검사가 고치라고 알려 줌 */
static void acCanonLib(wchar_t *lib) { for (int i = 0; i < NACI; i++) if (!wcscmp(ACI[i].lib, L"@lib") && !_wcsicmp(ACI[i].label, lib)) { wcsncpy(lib, ACI[i].label, 63); lib[63] = 0; return; } }
/* 파일 하나의 이름들: mode 0 = 지금 파일 (Use 별칭 · 변수 · 함수 · 매개변수) · 1 = 다른 파일 (공유 변수만) · 2 = 라이브러리 (wantLib 이면 함수 · 변수 → @mem) */
static void acSymsOf(const wchar_t *t, int mode, const wchar_t *fname, const wchar_t *wantLib) {
    static const wchar_t *TYS[] = {L"int", L"float", L"string", L"bit", L"list", L"compound", L"data", L"matrix"};
    const wchar_t *dst = mode == 2 ? L"@mem" : L"@dyn";
    if (mode == 2) {   /* Lib id X 가 맞는지 (없으면 파일 이름) */
        int ok = 0, found = 0; for (int i = 0; t[i] && !found; i++) if (acAtKw(t, i, L"Lib")) { int j = i + 3; acWs(t, &j); if (acAtKw(t, j, L"id")) { j += 2; acWs(t, &j); wchar_t id[64]; acId(t, &j, id, 64); found = 1; ok = !wcscmp(id, wantLib); } }
        if (!found) { wchar_t b[MAX_PATH]; wcsncpy(b, baseName(fname), MAX_PATH - 1); b[MAX_PATH - 1] = 0; wchar_t *dot = wcsrchr(b, L'.'); if (dot) *dot = 0; ok = !wcscmp(b, wantLib); }
        if (!ok) return;
    }
    for (int i = 0; t[i]; i++) {
        if (i && acIsW(t[i - 1])) continue;
        if (acAtKw(t, i, L"Type")) {   /* 사용자 정의 타입 — 프로젝트 전체 · var ␣ 의 형식 목록에 */
            int j = i + 4; if (!acWs(t, &j)) continue; wchar_t nm[64]; if (!acId(t, &j, nm, 64) || iswdigit(nm[0])) continue; acWs(t, &j); if (t[j] != L'{') continue;
            wchar_t ins[72]; _snwprintf(ins, 72, L"%ls ", nm); ins[71] = 0; acDyn(L"@type", nm, L"type", L"Type", ins, L"");
            if (mode != 2) { wchar_t ci[72]; _snwprintf(ci, 72, L"%ls($0)", nm); ci[71] = 0; acDyn(dst, nm, L"func", L"Type", ci, L""); }
        } else if (mode == 0 && (acAtKw(t, i, L"Use") || acAtKw(t, i, L"use"))) {
            int j = i + 3; if (!acWs(t, &j)) continue; wchar_t lib[64], al[64]; if (!acId(t, &j, lib, 64)) continue; if (!acWs(t, &j) || !acAtKw(t, j, L"call")) continue; j += 4; acWs(t, &j); if (!acId(t, &j, al, 64)) continue;
            acCanonLib(lib); wchar_t ins[80]; _snwprintf(ins, 80, L"%ls.", al); ins[79] = 0; acDyn(dst, al, L"module", lib, ins, lib);
        } else if (acAtKw(t, i, L"var")) {
            int j = i + 3, pub = 0; if (!acWs(t, &j)) continue;
            if (acAtKw(t, j, L"public")) { pub = 1; j += 6; acWs(t, &j); }
            wchar_t ty[64]; if (!acId(t, &j, ty, 48)) continue; int okt = iswupper(ty[0]) != 0; for (int q = 0; q < 8; q++) okt |= !wcscmp(ty, TYS[q]); if (!okt) continue;   /* Type 으로 만든 형식 (대문자로 시작) 도 */
            if (t[j] == L'[' || (!wcscmp(ty, L"matrix") && (acWs(t, &j), t[j] == L'['))) { int a = j; while (t[j] && t[j] != L']' && t[j] != L'\r') j++; if (t[j] == L']') { j++; int n = j - a; if (n > 14) n = 14; size_t tl = wcslen(ty); wcsncpy(ty + tl, t + a, n); ty[tl + n] = 0; } }
            if (!acWs(t, &j) || !acAtKw(t, j, L"call")) continue; j += 4; acWs(t, &j); wchar_t nm[64]; if (!acId(t, &j, nm, 64) || iswdigit(nm[0])) continue;
            if (mode == 1 && !pub) continue;
            wchar_t det[96]; _snwprintf(det, 96, L"%ls%ls", pub ? L"public " : L"", ty); det[95] = 0;
            acDyn(dst, nm, mode == 2 ? L"var" : pub ? L"pub" : L"var", det, nm, mode == 1 ? baseName(fname) : L"");
        } else if (mode != 2 && acAtKw(t, i, L"run")) {   /* run call 이름 loadedAtStart { — 어느 파일에서나 이름(); 으로 부름 */
            int j = i + 3, ls = 0; wchar_t nm[64] = L"", w[64];
            for (;;) { acWs(t, &j); if (!acIsW(t[j]) || !acId(t, &j, w, 64)) break;
                if (!wcscmp(w, L"loadedAtStart")) ls = 1; else if (!wcscmp(w, L"call")) { acWs(t, &j); if (!acIsW(t[j]) || !acId(t, &j, nm, 64)) break; } else break; }
            if (ls && nm[0] && t[j] == L'{') { wchar_t ins[72]; _snwprintf(ins, 72, L"%ls();", nm); ins[71] = 0; acDyn(dst, nm, L"func", L"()", ins, mode == 1 ? baseName(fname) : L"run loadedAtStart"); }
        } else if (mode != 1 && acAtKw(t, i, L"func")) {
            int j = i + 4; if (!acWs(t, &j)) continue; wchar_t a1[64], nm[64]; if (!acId(t, &j, a1, 64)) continue; int k = j; acWs(t, &k);
            if (acIsW(t[k])) { j = k; if (!acId(t, &j, nm, 64)) continue; } else wcscpy(nm, a1);
            acWs(t, &j); if (t[j] != L'(') continue; int ps = ++j; while (t[j] && t[j] != L')' && t[j] != L'{') j++; if (t[j] != L')') continue;
            wchar_t det[160]; int pl = j - ps; if (pl > 150) pl = 150; det[0] = L'('; wcsncpy(det + 1, t + ps, pl); det[pl + 1] = L')'; det[pl + 2] = 0;
            wchar_t ins[80]; _snwprintf(ins, 80, L"%ls($0)", nm); ins[79] = 0; acDyn(dst, nm, L"func", det, ins, L"");
            if (mode == 0) for (int q = ps; q < j; ) {   /* 매개변수: "형식 이름" */
                acWs(t, &q); wchar_t pt[64], pn[64]; if (!acId(t, &q, pt, 64)) { q++; continue; } acWs(t, &q); if (acId(t, &q, pn, 64)) acDyn(dst, pn, L"param", pt, pn, nm);
                while (q < j && t[q] != L',') q++; q++;
            }
        }
    }
}
static void acSymsFile(const wchar_t *path, int mode, const wchar_t *wantLib) {
    DWORD n; char *b = readFileA(path, &n); if (!b) return;
    int m = MultiByteToWideChar(CP_UTF8, 0, b, (int)n, NULL, 0); wchar_t *w = malloc((m + 1) * sizeof(wchar_t)); MultiByteToWideChar(CP_UTF8, 0, b, (int)n, w, m); w[m] = 0; free(b);
    wchar_t *t = acStrip(w, m, 0); acSymsOf(t, mode, path, wantLib); free(t); free(w);
}
/* 프로젝트의 다른 .jb · .jbl (깊이 3 까지): mode 1 = 공유 변수 · 2 = 라이브러리 멤버 */
static void acSymsDir(const wchar_t *dir, int depth, int mode, const wchar_t *wantLib) {
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f); if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (f.cFileName[0] == L'.') continue;
        wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\%ls", dir, f.cFileName); p[MAX_PATH - 1] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (depth < 3) acSymsDir(p, depth + 1, mode, wantLib); continue; }
        if (!extIs(p, mode == 2 ? L".jbl" : L".jb.jbl") || (CURD >= 0 && !_wcsicmp(p, DOCS[CURD].path))) continue;
        acSymsFile(p, mode, wantLib);
    } while (FindNextFileW(h, &f));
    FindClose(h);
}
/* 블록 안 이름 (@dyn): true · false · obj · 지금 파일의 별칭 · 변수 · 함수 · 매개변수 · 다른 파일의 공유 변수 */
static void acDynBlock(const wchar_t *w, int L) {
    acDyn(L"@dyn", L"true", L"const", L"bit", L"true", L""); acDyn(L"@dyn", L"false", L"const", L"bit", L"false", L"");
    acDyn(L"@dyn", L"obj", L"keyword", L"obj.id.Position", L"obj.", L"");
    wchar_t *t = acStrip(w, L, 0); acSymsOf(t, 0, CURD >= 0 ? DOCS[CURD].path : L"", NULL); free(t);
    if (PROJ[0]) acSymsDir(PROJ, 0, 1, NULL);
}
/* obj. 뒤: 프로젝트의 오브젝트 id (만드는 함수의 첫 문자열 · setText 는 둘째) */
static void acObjIdsOf(const wchar_t *w, int L) {
    static const wchar_t *FN[] = {L"setObject", L"setObjCyl", L"setObjPlg", L"setText", L"setCube", L"setSphere", L"setCylinder", L"setPlane", L"setModel", L"setShape", L"setLathe", L"setBlob", L"setSurface", L"setCollider", L"setColider", L"setTrigger", L"BelongObj"};
    wchar_t *t = acStrip(w, L, 1);
    for (int i = 0; t[i]; i++) {
        if (!(i && t[i - 1] == L'.')) continue;
        for (int f = 0; f < (int)(sizeof FN / sizeof *FN); f++) {
            int n = (int)wcslen(FN[f]); if (wcsncmp(t + i, FN[f], n) || acIsW(t[i + n])) continue;
            int j = i + n; acWs(t, &j); if (t[j] != L'(') break; j++;
            int want = !wcscmp(FN[f], L"setText") ? 2 : 1, got = 0, dp = 0;
            for (; t[j] && t[j] != L'\r' && t[j] != L';'; j++) {
                if (t[j] == L'(' || t[j] == L'[') dp++; else if (t[j] == L')' || t[j] == L']') { if (!dp--) break; }
                else if (t[j] == L'"') { int a = ++j; while (t[j] && t[j] != L'"' && t[j] != L'\r') { if (t[j] == L'\\' && t[j + 1]) j++; j++; } if (t[j] != L'"') break;
                    if (++got == want) { wchar_t id[64]; int m = j - a; int okid = m > 0 && m < 63; for (int q = 0; okid && q < m; q++) okid = acIsW(t[a + q]); if (okid && !iswdigit(t[a])) { wcsncpy(id, t + a, m); id[m] = 0; wchar_t ins[72]; _snwprintf(ins, 72, L"%ls.", id); ins[71] = 0; acDyn(L"@mem", id, L"module", L"obj", ins, L""); } break; } }
            }
            break;
        }
    }
    free(t);
}
static void acObjIdsDir(const wchar_t *dir, int depth) {
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f); if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (f.cFileName[0] == L'.') continue;
        wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\%ls", dir, f.cFileName); p[MAX_PATH - 1] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (depth < 3) acObjIdsDir(p, depth + 1); continue; }
        if (!extIs(p, L".jb.jbl") || (CURD >= 0 && !_wcsicmp(p, DOCS[CURD].path))) continue;
        DWORD n; char *b = readFileA(p, &n); if (!b) continue;
        int m = MultiByteToWideChar(CP_UTF8, 0, b, (int)n, NULL, 0); wchar_t *w = malloc((m + 1) * sizeof(wchar_t)); MultiByteToWideChar(CP_UTF8, 0, b, (int)n, w, m); w[m] = 0; free(b);
        acObjIdsOf(w, m); free(w);
    } while (FindNextFileW(h, &f));
    FindClose(h);
}
/* 지금 파일의 "Use 라이브러리 call 별칭;" (use 도) 에서 별칭 → 라이브러리 (내장 이름은 대소문자를 맞춰서) */
static int aliasLib(const wchar_t *alias, int an, wchar_t *lib) {
    int L; wchar_t *w = editTextRE(&L); wchar_t *t = acStrip(w, L, 0); free(w); int found = 0;
    for (int i = 0; t[i] && !found; i++) {
        if (!(acAtKw(t, i, L"Use") || acAtKw(t, i, L"use"))) continue;
        int j = i + 3; if (!acWs(t, &j)) continue; wchar_t lb[64], al[64]; if (!acId(t, &j, lb, 64)) continue; if (!acWs(t, &j) || !acAtKw(t, j, L"call")) continue; j += 4; acWs(t, &j);
        int n = acId(t, &j, al, 64); if (n == an && !wcsncmp(al, alias, an)) { wcscpy(lib, lb); acCanonLib(lib); found = 1; }
    }
    free(t); return found;
}
static int acHasLib(const wchar_t *lib) { for (int i = 0; i < NACI; i++) if (!wcscmp(ACI[i].lib, lib)) return 1; return 0; }
/* run 과 { 사이 (꾸밈말 자리): 1 = 꾸밈말 목록 (@run) · 2 = run call 뒤 (이름을 지음) · 0 = 아님 (괄호 · 문자열 안 · { 뒤) · 이미 쓴 꾸밈말은 RUNHAS 에 */
static wchar_t RUNHAS[260];
static int acRunCtx(const wchar_t *p) {
    while (*p == ' ' || *p == '\t') p++;
    if (wcsncmp(p, L"run", 3) || (p[3] != ' ' && p[3] != '\t')) return 0;
    int str = 0, d = 0, o = 0; wchar_t last = 0;
    for (p += 3; *p && o < 250; p++) {
        if (str) { if (*p == '"') str = 0; continue; }
        if (*p == '"') { str = 1; last = '"'; continue; }
        if (*p == '{' || (*p == '/' && (p[1] == '/' || p[1] == '*'))) return 0;
        if (*p == '(') d++; else if (*p == ')') d--;
        else if (!d) RUNHAS[o++] = *p;
        if (*p == ')') RUNHAS[o++] = ' ';
        last = *p;
    }
    RUNHAS[o] = 0; if (str || d || (last != ' ' && last != '\t')) return 0;
    while (o && (RUNHAS[o - 1] == ' ' || RUNHAS[o - 1] == '\t')) o--;
    return o >= 4 && !wcsncmp(RUNHAS + o - 4, L"call", 4) && (o == 4 || !acIsW(RUNHAS[o - 5])) ? 2 : 1;
}
static int acRunHas(const wchar_t *k) { size_t n = wcslen(k); for (const wchar_t *q = RUNHAS; (q = wcsstr(q, k)); q += n) if ((q == RUNHAS || !acIsW(q[-1])) && !acIsW(q[n])) return 1; return 0; }
static int acRunOk(const wchar_t *k) {   /* 같은 꾸밈말은 한 번 · 같이 못 쓰는 짝은 뺌 */
    static const wchar_t *X[][2] = {{L"belongObj", L"belongClass"}, {L"isCloned", L"belongClass"}, {L"setCore", L"setMultiCore"}, {L"loadedAtStart", L"belongObj"}, {L"loadedAtStart", L"belongClass"}, {L"loadedAtStart", L"isCloned"}, {L"loadedAtStart", L"setCore"}, {L"loadedAtStart", L"setMultiCore"}, {L"loadedAtStart", L"setVirtualCore"}};
    if (acRunHas(k)) return 0;
    for (int i = 0; i < (int)(sizeof X / sizeof *X); i++) for (int s = 0; s < 2; s++) if (!wcscmp(k, X[i][s]) && acRunHas(X[i][!s])) return 0;
    return 1;
}
static int acWant(const AcItem *a) {
    const wchar_t *l = a->lib;
    if (!wcscmp(acLib, L"*")) return !wcscmp(l, L"jawbreaker") || !wcscmp(l, L"@stmt") || !wcscmp(l, L"@dyn");
    if (!wcscmp(acLib, L"@expr")) return !wcscmp(l, L"jawbreaker") || !wcscmp(l, L"@dyn");   /* @expr = 줄 가운데 (식) — 문장 (if · var · Use …) 은 빼고 */
    if (!wcscmp(acLib, L"@type")) return !wcscmp(l, L"@type") || !wcscmp(l, L"@typeP");   /* var ␣ = public + 형식 · var public ␣ = 형식만 (@typeO) */
    if (!wcscmp(acLib, L"@typeO")) return !wcscmp(l, L"@type");
    if (!wcscmp(acLib, L"@run")) return !wcscmp(l, L"@run") && acRunOk(a->label);
    return !wcscmp(l, acLib);
}
static int acRowCmp(const void *x, const void *y) {
    const AcItem *a = acAt(*(const int *)x), *b = acAt(*(const int *)y);
    int r = ACK[acKind(a->kind)].rank - ACK[acKind(b->kind)].rank; if (r) return r;
    r = _wcsicmp(a->label, b->label); return r ? r : *(const int *)x - *(const int *)y;
}
static void acFill(const wchar_t *prefix) {
    SendMessageW(hAc, LB_RESETCONTENT, 0, 0); nAcShown = 0; size_t pl = wcslen(prefix);
    for (int pass = 0; pass < 3; pass++) {   /* 앞이 대소문자까지 맞는 것 (U → Use) · 앞이 맞는 것 · 안에 든 것 — 같은 단계 안에서는 종류 순위 · 이름 순 (Lite 와 같음) */
        int from = nAcShown;
        for (int i = 0; i < NACI + NACD && nAcShown < 400; i++) {
            AcItem *a = acAt(i); if (!acWant(a)) continue;
            int exact = pl && !wcsncmp(a->label, prefix, pl), pre = !_wcsnicmp(a->label, prefix, pl), in = !pre && pl && wcsstr(a->label, prefix);
            if (pass == 0 ? !exact : pass == 1 ? !pre || exact : !in) continue;
            int dup = 0; for (int k = 0; k < nAcShown; k++) if (!wcscmp(acAt(acShown[k])->label, a->label)) dup = 1;
            if (dup) continue;
            acShown[nAcShown++] = i;
        }
        qsort(acShown + from, nAcShown - from, sizeof(int), acRowCmp);
    }
    for (int k = 0; k < nAcShown; k++) { AcItem *a = acAt(acShown[k]); wchar_t row[700]; _snwprintf(row, 700, L"%ls\t%ls", a->label, a->detail); row[699] = 0; SendMessageW(hAc, LB_ADDSTRING, 0, (LPARAM)row); }
    if (!nAcShown) { acClose(); return; }
    SendMessageW(hAc, LB_SETCURSEL, 0, 0);
    AcItem *a = acAt(acShown[0]); status(L"%ls %ls — %ls", a->label, a->detail, a->doc);
}
static void acShow(const wchar_t *lib, int start) {
    if (CURD < 0 || DOCS[CURD].ro) return;
    wcsncpy(acLib, lib, 63); acStart = start;
    CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    int L; wchar_t *w = editTextRE(&L); wchar_t pre[128] = L""; int n = cr.cpMax - start; if (n > 0 && n < 127 && start + n <= L) { wcsncpy(pre, w + start, n); pre[n] = 0; } free(w);
    acFill(pre); if (!nAcShown) return;
    POINTL pt; SendMessageW(hEdit, EM_POSFROMCHAR, (WPARAM)&pt, start); POINT p = {pt.x - SC(26), pt.y + SC(20)}; ClientToScreen(hEdit, &p);
    SetWindowPos(hAc, HWND_TOPMOST, p.x, p.y + SC(4), SC(500), SC(26) * (nAcShown < 9 ? nAcShown : 9) + SC(4), SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
static void acRefilter(void) {
    if (!acOpen()) return;
    CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (cr.cpMax < acStart) { acClose(); return; }
    int L; wchar_t *w = editTextRE(&L); wchar_t pre[128] = L""; int n = cr.cpMax - acStart;
    if (!n && !(acStart > 0 && acStart <= L && w[acStart - 1] == L'.') && wcscmp(acLib, L"@lib") && wcsncmp(acLib, L"@type", 5) && wcscmp(acLib, L"@call") && wcscmp(acLib, L"@run")) { free(w); acClose(); return; }   /* 친 글자를 다 지움 = 닫음 (전에는 모든 이름이 나옴) · 점 뒤 · Use ␣ · var ␣ 는 그대로 */
    int okp = n >= 0 && n < 127; if (okp) { wcsncpy(pre, w + acStart, n); pre[n] = 0; for (int i = 0; i < n; i++) if (!(iswalnum(pre[i]) || pre[i] == L'_' || pre[i] == L' ')) okp = 0; }
    free(w);
    if (!okp) { acClose(); return; }
    acFill(pre);
    if (!nAcShown) { acClose(); return; }
    SetWindowPos(hAc, NULL, 0, 0, SC(500), SC(26) * (nAcShown < 9 ? nAcShown : 9) + SC(4), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);   /* 줄어든 목록에 맞춤 */
}
static void acManual(void);
static void acAccept(void) {
    int k = (int)SendMessageW(hAc, LB_GETCURSEL, 0, 0); if (k < 0 || k >= nAcShown) { acClose(); return; }
    AcItem *a = acAt(acShown[k]); acClose();
    CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    /* 지금 줄의 들여쓰기 */
    int line = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, acStart), ls = (int)SendMessageW(hEdit, EM_LINEINDEX, line, 0);
    int L; wchar_t *w = editTextRE(&L); wchar_t ind[64]; int ni = 0; for (int i = ls; i < L && ni < 63 && (w[i] == L' ' || w[i] == L'\t'); i++) ind[ni++] = w[i]; ind[ni] = 0; free(w);
    const wchar_t *src = a->ins && a->ins[0] ? a->ins : a->label; size_t sl = wcslen(src);
    wchar_t *out = malloc((sl * (ni + 2) + 2) * sizeof(wchar_t)); int o = 0, caret = -1;
    for (size_t i = 0; i < sl; i++) {
        if (src[i] == L'$' && src[i + 1] == L'0') { caret = o; i++; continue; }
        if (src[i] == L'\n') { out[o++] = L'\r'; for (int q = 0; q < ni; q++) out[o++] = ind[q]; continue; }
        out[o++] = src[i];
    }
    out[o] = 0;
    /* 이어서 목록: 별칭. · obj. · 오브젝트 id. · "Use " · "var " · "public " · 형식 뒤 (Lite 의 retrigger) */
    int retrig = (o > 0 && (out[o - 1] == L'.' || out[o - 1] == L' ') && caret < 0) || (caret == o && o > 0 && out[o - 1] == L' ');
    CHARRANGE rr = {acStart, cr.cpMax}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&rr); SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)out);
    if (caret >= 0) { CHARRANGE c2 = {acStart + caret, acStart + caret}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c2); }
    free(out);
    if (retrig) acManual();
}
/* 앞에 쓴 것에 따라 목록을 제한: 줄 처음 = 문장 + 기본 · Use ␣ = 라이브러리 · Use 이름 ␣ = call · var ␣ = public + 형식 · var 형식 ␣ = call
 *   call · func 뒤 (이름을 지음) = 없음 · 그 밖의 줄 가운데 = 기본 함수 + 파일의 이름 (@expr) · lib 이 "" 이면 띄우지 않음 */
static int acWord(const wchar_t **q) { const wchar_t *a = *q; while (iswalnum(**q) || **q == L'_') (*q)++; return (int)(*q - a); }
static int acSp(const wchar_t **q) { const wchar_t *a = *q; while (**q == L' ' || **q == L'\t') (*q)++; return (int)(*q - a); }
static void acCtx(const wchar_t *w, int ls, int s, wchar_t *lib) {
    wchar_t pre[256]; int n = s - ls; if (n < 0) n = 0; if (n > 255) n = 255; wcsncpy(pre, w + ls, n); pre[n] = 0;
    const wchar_t *q = pre; acSp(&q);
    if (!*q) { wcscpy(lib, L"*"); return; }
    if (*q == L'}') { q++; acSp(&q); if (!*q) { wcscpy(lib, L"*"); return; } }   /* } else … */
    { int rc = acRunCtx(q); if (rc) { wcscpy(lib, rc == 1 ? L"@run" : L""); return; } }   /* run ␣ = belongObj · isCloned · belongClass · call · setCore … */
    const wchar_t *k = q; int kl = acWord(&q);
    if ((kl == 3 && !_wcsnicmp(k, L"Use", 3) && (k[0] == L'U' || k[0] == L'u') && k[1] == L's' && k[2] == L'e') || (kl == 3 && !wcsncmp(k, L"var", 3))) {
        int isUse = k[0] != L'v', pub = 0; if (!acSp(&q)) { wcscpy(lib, L"@expr"); return; }
        if (!*q) { wcscpy(lib, isUse ? L"@lib" : L"@type"); return; }
        if (!isUse && !wcsncmp(q, L"public", 6) && (q[6] == L' ' || q[6] == L'\t')) { q += 6; acSp(&q); pub = 1; if (!*q) { wcscpy(lib, L"@typeO"); return; } }
        (void)pub;
        if (*q == L'"') { q++; while (*q && *q != L'"') q++; if (*q) q++; } else if (!acWord(&q)) { wcscpy(lib, L""); return; }   /* Use "파일" · Use c "x.c" */
        if (*q == L'[') { while (*q && *q != L']') q++; if (*q) q++; }   /* matrix[2, 3] */
        if (isUse && *q == L' ' ) { const wchar_t *q2 = q; acSp(&q2); if (*q2 == L'"') { q = q2 + 1; while (*q && *q != L'"') q++; if (*q) q++; } }   /* Use c "x.c" */
        if (!acSp(&q)) { wcscpy(lib, L""); return; }   /* 아직 이름을 치는 중 */
        if (!*q) { wcscpy(lib, L"@call"); return; }
        const wchar_t *c = q; int cl = acWord(&q);
        if (cl == 4 && !wcsncmp(c, L"call", 4) && acSp(&q) && !*q) { wcscpy(lib, L""); return; }   /* call 뒤 = 이름 */
        if (!*q && !(cl == 4 && !wcsncmp(c, L"call", 4))) { wcscpy(lib, L"@call"); return; }
        wcscpy(lib, isUse ? L"" : L"@expr"); return;
    }
    if ((kl == 4 && !wcsncmp(k, L"func", 4)) && acSp(&q)) { const wchar_t *q2 = q; acWord(&q2); if (!*q2) { wcscpy(lib, L""); return; } }   /* func 이름 */
    { int L2 = (int)wcslen(pre); while (L2 > 0 && (pre[L2 - 1] == L' ' || pre[L2 - 1] == L'\t')) L2--; if (L2 >= 4 && !wcsncmp(pre + L2 - 4, L"call", 4) && (L2 == 4 || !(iswalnum(pre[L2 - 5]) || pre[L2 - 5] == L'_')) && L2 < (int)wcslen(pre)) { wcscpy(lib, L""); return; } }   /* … save as / call 뒤 이름 */
    wcscpy(lib, L"@expr");
}
/* Ctrl+Space · 글자를 친 뒤: 지금 단어 (와 앞의 "별칭." · "obj." · "obj.id." · "리스트.") 를 보고 목록을 띄움 */
static void acManual(void) {
    if (CURD < 0 || langOf(DOCS[CURD].path) != LG_JB) return;   /* 자동완성은 JB 파일만 */
    CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    int L; wchar_t *w = editTextRE(&L); int s = cr.cpMax; if (s > L) s = L; while (s > 0 && (iswalnum(w[s - 1]) || w[s - 1] == L'_')) s--;
    int depth, inStr, com; acScanPos(w, s, &depth, &inStr, &com);
    if (inStr || com || (s < cr.cpMax && iswdigit(w[s])) || (s > 0 && (w[s - 1] == L')' || w[s - 1] == L']' || w[s - 1] == L'"'))) { free(w); return; }   /* ) ] " 바로 뒤에는 이름이 올 수 없음 */
    wchar_t lib[64] = L"*"; acDynReset();
    if (s > 0 && w[s - 1] == L'.') {
        int a = s - 1; while (a > 0 && (iswalnum(w[a - 1]) || w[a - 1] == L'_')) a--;
        int b = a > 0 && w[a - 1] == L'.' ? a - 1 : -1, b0 = b; if (b >= 0) while (b0 > 0 && (iswalnum(w[b0 - 1]) || w[b0 - 1] == L'_')) b0--;
        int isObj = s - 1 - a == 3 && !wcsncmp(w + a, L"obj", 3) && (a == 0 || w[a - 1] != L'.');
        int isObjId = b >= 0 && b - b0 == 3 && !wcsncmp(w + b0, L"obj", 3) && (b0 == 0 || w[b0 - 1] != L'.');
        if (isObj) {   /* obj. = 오브젝트 id + 바꾸는 중인 오브젝트의 값 */
            acObjIdsOf(w, L); if (PROJ[0]) acObjIdsDir(PROJ, 0);
            static const wchar_t *XV[] = {L"Xscale", L"Yscale", L"Xpos", L"Ypos", L"Xvel", L"Yvel"};
            for (int i = 0; i < 6; i++) acDyn(L"@mem", XV[i], L"const", L"float", XV[i], L"");
            wcscpy(lib, L"@mem");
        } else if (isObjId) {   /* obj.id. = 오브젝트 값 (Lite 의 OBJ_AC) */
            static const wchar_t *OP[][2] = {{L"Position", L"matrix[1, 2]"}, {L"Scale", L"matrix[1, 2]"}, {L"Color", L"string"}, {L"Text", L"string"}, {L"Xpos", L"float"}, {L"Ypos", L"float"}, {L"Xscale", L"float"}, {L"Yscale", L"float"},
                {L"Velocity", L"matrix[1, 2]"}, {L"Xvel", L"float"}, {L"Yvel", L"float"}, {L"IsTrigged", L"bit"}, {L"TriggedId", L"string"}};
            for (int i = 0; i < (int)(sizeof OP / sizeof *OP); i++) acDyn(L"@mem", OP[i][0], L"var", OP[i][1], OP[i][0], L"");
            wcscpy(lib, L"@mem");
        } else if (aliasLib(w + a, s - 1 - a, lib)) {   /* 별칭. = 그 라이브러리 (내장 · 프로젝트의 .jbl) */
            if (!acHasLib(lib)) { wchar_t want[64]; wcscpy(want, lib); if (PROJ[0]) acSymsDir(PROJ, 0, 2, want); wcscpy(lib, NACD ? L"@mem" : L""); }
        } else {   /* 리스트 변수. = add · insert · remove · clear · length · find */
            wchar_t nm[64]; int nl = s - 1 - a; lib[0] = 0;
            if (nl > 0 && nl < 63) { wcsncpy(nm, w + a, nl); nm[nl] = 0; acDynBlock(w, L);
                int isList = 0; for (int i = 0; i < NACD; i++) if (!wcscmp(ACD[i].label, nm) && wcsstr(ACD[i].detail, L"list")) isList = 1;
                acDynReset();
                if (isList) { static const wchar_t *LM[][4] = {{L"add", L"func", L"(x)", L"add($0)"}, {L"insert", L"func", L"(n, x)", L"insert($0)"}, {L"remove", L"func", L"(n)", L"remove($0)"}, {L"clear", L"func", L"()", L"clear()$0"}, {L"length", L"var", L"int", L"length"}, {L"find", L"func", L"(x) → int", L"find($0)"}};
                    for (int i = 0; i < 6; i++) acDyn(L"@mem", LM[i][0], LM[i][1], LM[i][2], LM[i][3], L""); wcscpy(lib, L"@mem"); } }
        }
    } else {
        int ls = s; while (ls > 0 && w[ls - 1] != L'\r') ls--; acCtx(w, ls, s, lib);
        if (!wcscmp(lib, L"*") && depth == 0) wcscpy(lib, extIs(DOCS[CURD].path, L".jbl") ? L"@topl" : L"@top");   /* 블록 밖 줄 처음 = Use · var · run (라이브러리: Lib · func) */
        else if (!wcscmp(lib, L"*") || !wcscmp(lib, L"@expr") || !wcscmp(lib, L"@type") || !wcscmp(lib, L"@typeO")) acDynBlock(w, L);   /* 형식 자리: 프로젝트의 Type 이름도 */
    }
    free(w);
    if (lib[0]) acShow(lib, s);
}
/* 글자를 친 뒤 */
static void acAfterChar(wchar_t ch) {
    if (CURD >= 0 && langOf(DOCS[CURD].path) != LG_JB) return;   /* js · C · … 에서는 JB 목록을 내지 않음 */
    if (acOpen() && ch != L' ') { acRefilter(); if (acOpen()) return; }   /* 목록이 닫혔으면 (예: '.') 이 글자로 다시 봄 */
    if (ch == L' ') {   /* 띄어쓰기는 앞을 먼저 봄 ("var" 목록의 "var public" 이 남아 형식 목록을 가리지 않게) */
        int wasOpen = acOpen();   /* "Use " 를 치자마자 라이브러리 목록 (예전: 첫 글자를 쳐야 나옴) */
        CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
        int ln = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax), ls = (int)SendMessageW(hEdit, EM_LINEINDEX, ln, 0), n = cr.cpMax - ls;
        if (n > 0 && n < 200 && CURD >= 0 && !DOCS[CURD].ro) { wchar_t t[208]; TEXTRANGEW tr = {{ls, cr.cpMax}, t}; int got = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr); t[got < 0 ? 0 : got] = 0;
            int inStr = 0; for (int i = 0; i < got; i++) { if (!inStr && t[i] == L'/' && t[i + 1] == L'/') return; if (t[i] == L'"' && (i == 0 || t[i - 1] != L'\\')) inStr = !inStr; } if (inStr) return;
            wchar_t lib[64]; acCtx(t, 0, got, lib); if (!wcscmp(lib, L"@lib") || !wcscmp(lib, L"@type") || !wcscmp(lib, L"@typeO") || !wcscmp(lib, L"@call") || !wcscmp(lib, L"@run")) { acClose(); acDynReset(); if (lib[1] == L't') { int L2; wchar_t *w2 = editTextRE(&L2); acDynBlock(w2, L2); free(w2); } acShow(lib, cr.cpMax); return; } }   /* Use ␣ · var ␣ · 이름 ␣ 뒤 */
        if (wasOpen) acRefilter();
        return;
    }
    if (iswalpha(ch) || ch == L'_' || ch == L'.') { acManual(); return; }   /* 단어를 치는 동안 · 점 뒤 (주석 · 문자열 · 숫자는 acManual 이 뺌) */
}

/* ================= 탭 (IntelliJ: 편집기 색 바탕 · 고른 탭은 밑줄) · 상태 줄 · 줄 번호 ================= */
static int TX[MAXDOC], TWD[MAXDOC], TSCROLL;
static void tabsMeasure(HDC dc) {
    int x = 0;
    for (int i = 0; i < NDOCS; i++) { TX[i] = x; TWD[i] = SC(12) + SC(16) + textW(dc, hFontUI, baseName(DOCS[i].path)) + SC(10) + SC(16) + SC(8); x += TWD[i]; }
}
static void tabsEnsure(int W) {
    if (CURD < 0) { TSCROLL = 0; return; }
    if (TX[CURD] - TSCROLL < 0) TSCROLL = TX[CURD];
    if (TX[CURD] + TWD[CURD] - TSCROLL > W) TSCROLL = TX[CURD] + TWD[CURD] - W;
    if (TSCROLL < 0) TSCROLL = 0;
}
static int extIs(const wchar_t *p, const wchar_t *list);
static int jsonLike(const wchar_t *p) { return extIs(p, L".json.jsonc.json5.yml.yaml"); }
static COLORREF fileColor(const wchar_t *p) {   /* 파일 종류 표시 색 (IntelliJ 의 파일 아이콘 색과 비슷하게) */
    const wchar_t *x = wcsrchr(p, L'.');
    if (x && !_wcsicmp(x, L".jb")) return RGB(207, 142, 109);
    if (x && !_wcsicmp(x, L".jbl")) return RGB(84, 138, 247);
    if (x && !_wcsicmp(x, L".jbs")) return RGB(230, 180, 80);
    if (x && !_wcsicmp(x, L".jbx")) return RGB(181, 132, 224);
    if (jsonLike(p)) return RGB(214, 92, 212);
    if (x && (!_wcsicmp(x, L".png") || !_wcsicmp(x, L".jpg") || !_wcsicmp(x, L".wav") || !_wcsicmp(x, L".ogg") || !_wcsicmp(x, L".mp3"))) return RGB(95, 184, 101);
    return TH.dim;
}
static void fileBadge(HDC dc, int x, int y, int sz, const wchar_t *p) {   /* 작은 파일 표시: 색 네모 + 첫 글자 */
    const wchar_t *x2 = wcsrchr(p, L'.'); wchar_t ch[2] = {x2 && x2[1] ? (wchar_t)towupper(x2[1]) : L'·', 0};
    roundRect(dc, x, y, sz, sz, SC(4), fileColor(p), fileColor(p));
    textAt(dc, hFontSmall, TH.bg, x, y, sz, sz, jsonLike(p) ? L"{}" : ch, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
/* ---- 탐색기 줄 그리기: ㄴ 표시 (위계) · ▸/▾ · 폴더 · 파일 아이콘 · 이름 ---- */
static void lineAt(HDC dc, COLORREF c, int w, int x1, int y1, int x2, int y2) {
    HPEN pn = CreatePen(PS_SOLID, w, c), op = SelectObject(dc, pn); MoveToEx(dc, x1, y1, NULL); LineTo(dc, x2, y2); SelectObject(dc, op); DeleteObject(pn);
}
static void polyFill(HDC dc, const POINT *pt, int n, COLORREF fill, COLORREF edge) {
    HBRUSH b = CreateSolidBrush(fill); HPEN pn = CreatePen(PS_SOLID, 1, edge);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pn); Polygon(dc, pt, n); SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(pn);
}
/* 탐색기 아이콘: 흑백 선 그림 (테마 글자색 쪽) · 파일 종류는 모양으로 구별 */
static COLORREF icoCol(void) { return mix(TH.panel, TH.text, 175); }
static void polyLine(HDC dc, const POINT *pt, int n, COLORREF c) {
    HPEN pn = CreatePen(PS_SOLID, SC(1) < 1 ? 1 : SC(1), c), op = SelectObject(dc, pn); Polyline(dc, pt, n); SelectObject(dc, op); DeleteObject(pn);
}
static void ellipseLine(HDC dc, int l, int t, int r, int b, COLORREF c, int fill) {
    HPEN pn = CreatePen(PS_SOLID, SC(1) < 1 ? 1 : SC(1), c); HBRUSH br = fill ? CreateSolidBrush(c) : NULL;
    HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, fill ? (HGDIOBJ)br : GetStockObject(NULL_BRUSH));
    Ellipse(dc, l, t, r, b); SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(pn); if (br) DeleteObject(br);
}
static void iconFolder(HDC dc, int x, int y, int sz, int open) {   /* 탭이 달린 폴더 테두리 (펼치면 앞면이 기울어짐) */
    COLORREF c = icoCol(); int w = sz - 1, h = sz * 3 / 4, top = y + (sz - h) / 2, t = sz / 6;
    POINT back[] = {{x, top + h}, {x, top}, {x + w * 2 / 5, top}, {x + w * 2 / 5 + t, top + t}, {x + w, top + t}, {x + w, top + h}, {x, top + h}};
    if (!open) { polyLine(dc, back, 7, c); return; }
    POINT bk[] = {{x + w - t, top + t * 2}, {x + w - t, top + t}, {x + w * 2 / 5 + t, top + t}, {x + w * 2 / 5, top}, {x, top}, {x, top + h}};
    polyLine(dc, bk, 6, c);
    POINT fr[] = {{x, top + h}, {x + t, top + t * 2}, {x + w, top + t * 2}, {x + w - t, top + h}, {x, top + h}}; polyLine(dc, fr, 5, c);
}
static int extIs(const wchar_t *p, const wchar_t *list) {   /* list = L".png.jpg" 꼴 */
    const wchar_t *x = wcsrchr(p, L'.'); if (!x || wcschr(x, L'\\')) return 0;
    size_t n = wcslen(x);
    for (const wchar_t *q = list; (q = wcschr(q, L'.')); q++) { size_t m = 1; while (q[m] && q[m] != L'.') m++; if (m == n && !_wcsnicmp(q, x, n)) return 1; }
    return 0;
}
static void iconFile(HDC dc, int x, int y, int sz, const wchar_t *p) {
    COLORREF c = icoCol(); int s = sz - 1, m = sz / 8;
    if (extIs(p, L".jb")) {   /* 코드: < > */
        POINT l[] = {{x + s * 5 / 12, y + m * 2}, {x + m, y + s / 2}, {x + s * 5 / 12, y + s - m * 2}}; polyLine(dc, l, 3, c);
        POINT r[] = {{x + s * 7 / 12, y + m * 2}, {x + s - m, y + s / 2}, {x + s * 7 / 12, y + s - m * 2}}; polyLine(dc, r, 3, c);
    } else if (extIs(p, L".jbl")) {   /* 라이브러리: 책 (등 · 띠) */
        POINT b[] = {{x + m * 2, y + m}, {x + s - m, y + m}, {x + s - m, y + s - m}, {x + m * 2, y + s - m}, {x + m * 2, y + m}}; polyLine(dc, b, 5, c);
        lineAt(dc, c, 1, x + m * 4, y + m, x + m * 4, y + s - m);
        lineAt(dc, c, 1, x + m * 5, y + s / 3, x + s - m * 2, y + s / 3);
    } else if (extIs(p, L".jbs")) {   /* 프로젝트 파일: 육각형 + 가운데 점 */
        int cx = x + s / 2, cy = y + s / 2, r = s / 2 - m / 2, hr = r * 7 / 8;
        POINT hx[] = {{cx, cy - r}, {cx + hr, cy - r / 2}, {cx + hr, cy + r / 2}, {cx, cy + r}, {cx - hr, cy + r / 2}, {cx - hr, cy - r / 2}, {cx, cy - r}}; polyLine(dc, hx, 7, c);
        ellipseLine(dc, cx - m, cy - m, cx + m + 1, cy + m + 1, c, 1);
    } else if (extIs(p, L".jbx")) {   /* 사용자 라이브러리 묶음: 상자 */
        int t = s / 4;
        POINT bx[] = {{x + m, y + t}, {x + s / 2, y + m}, {x + s - m, y + t}, {x + s - m, y + s - t}, {x + s / 2, y + s - m}, {x + m, y + s - t}, {x + m, y + t}}; polyLine(dc, bx, 7, c);
        POINT in[] = {{x + m, y + t}, {x + s / 2, y + t * 2 - m}, {x + s - m, y + t}}; polyLine(dc, in, 3, c);
        lineAt(dc, c, 1, x + s / 2, y + t * 2 - m, x + s / 2, y + s - m);
    } else if (extIs(p, L".png.jpg.jpeg.gif.bmp.webp.ico")) {   /* 그림: 틀 · 산 · 해 */
        POINT f[] = {{x + m, y + m * 2}, {x + s - m, y + m * 2}, {x + s - m, y + s - m * 2}, {x + m, y + s - m * 2}, {x + m, y + m * 2}}; polyLine(dc, f, 5, c);
        POINT mt[] = {{x + m * 2, y + s - m * 3}, {x + s * 2 / 5, y + s / 2}, {x + s * 3 / 5, y + s * 2 / 3}, {x + s * 3 / 4, y + s / 2 + m}, {x + s - m * 2, y + s - m * 3}}; polyLine(dc, mt, 5, c);
        ellipseLine(dc, x + s - m * 5, y + m * 3, x + s - m * 3, y + m * 5, c, 1);
    } else if (extIs(p, L".wav.mp3.ogg.m4a.flac")) {   /* 소리: 음표 */
        int hx = x + s / 3, hy = y + s - m * 3;
        ellipseLine(dc, hx - m * 2, hy - m - m / 2, hx + m, hy + m + m / 2, c, 1);
        lineAt(dc, c, 1, hx + m - 1, hy, hx + m - 1, y + m);
        POINT fl[] = {{hx + m - 1, y + m}, {x + s - m * 2, y + m * 3}, {x + s - m * 2, y + m * 5}}; polyLine(dc, fl, 3, c);
    } else if (extIs(p, L".ttf.otf.woff.woff2")) {   /* 글꼴: A */
        POINT a[] = {{x + m * 2, y + s - m}, {x + s / 2, y + m}, {x + s - m * 2, y + s - m}}; polyLine(dc, a, 3, c);
        lineAt(dc, c, 1, x + s / 3, y + s * 2 / 3, x + s * 2 / 3, y + s * 2 / 3);
    } else if (extIs(p, L".json.jsonc.json5.yml.yaml")) {   /* JSON · YAML: { } — 굵은 글자로 (선으로 그리면 작은 크기에서 .jb 의 < > 와 같아 보였음) */
        static HFONT fj; static int fjz; if (!fj || fjz != sz) { if (fj) DeleteObject(fj); fj = CreateFontW(-(sz * 14 / 16), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Consolas"); fjz = sz; }
        textAt(dc, fj, c, x - m, y - m, sz / 2 + m + 1, sz + m, L"{", DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX); textAt(dc, fj, c, x + sz / 2, y - m, sz / 2 + m + 1, sz + m, L"}", DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else if (extIs(p, L".js.mjs.cjs.ts.c.h.cpp.hpp.cc.cxx.hh.cs.py.php.bat.cmd")) {   /* 다른 언어: 테두리 + 짧은 이름 (JS · TS · C · H · C++ · C# · PY · PHP · BAT) */
        const wchar_t *lb = extIs(p, L".js.mjs.cjs") ? L"JS" : extIs(p, L".ts") ? L"TS" : extIs(p, L".c") ? L"C" : extIs(p, L".h.hh.hpp") ? L"H" : extIs(p, L".cs") ? L"C#" : extIs(p, L".py") ? L"PY" : extIs(p, L".php") ? L"PHP" : extIs(p, L".bat.cmd") ? L">_" : L"C++";
        static HFONT fIco[2]; static int fSz; if (!fIco[0] || fSz != sz) { for (int q = 0; q < 2; q++) { if (fIco[q]) DeleteObject(fIco[q]); fIco[q] = CreateFontW(-(sz * (q ? 6 : 9) / 16), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); } fSz = sz; }
        POINT b[] = {{x + m / 2, y + m * 2}, {x + s - m / 2, y + m * 2}, {x + s - m / 2, y + s - m * 2}, {x + m / 2, y + s - m * 2}, {x + m / 2, y + m * 2}}; polyLine(dc, b, 5, c);
        textAt(dc, fIco[wcslen(lb) > 2], c, x, y + m * 2, s + 1, s - m * 4 + 1, lb, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else {   /* 그 밖: 귀퉁이가 접힌 종이 + 글 줄 */
        int w = s * 3 / 4, l = x + (s - w) / 2, f = s / 4;
        POINT pg[] = {{l, y}, {l + w - f, y}, {l + w, y + f}, {l + w, y + s}, {l, y + s}, {l, y}}; polyLine(dc, pg, 6, c);
        POINT ear[] = {{l + w - f, y}, {l + w - f, y + f}, {l + w, y + f}}; polyLine(dc, ear, 3, c);
        lineAt(dc, c, 1, l + m, y + s / 2, l + w - m, y + s / 2); lineAt(dc, c, 1, l + m, y + s * 3 / 4, l + w - m, y + s * 3 / 4);
    }
}
static HTREEITEM DROPHI;   /* 끌어 놓을 곳 (강조) */
/* 플러그인 표시: 트리 항목 색 · 글자 (uTreeMark) · 상태 줄 칸 (uStatusSlot) */
typedef struct { wchar_t *path; COLORREF col; wchar_t badge[8]; } TMark;
static TMark *TMK; static int NTMK; static wchar_t PLSLOT[160];
static int tmarkOf(const wchar_t *p, int dir) {
    if (!p || !NTMK) return -1; size_t L = wcslen(p);
    for (int i = 0; i < NTMK; i++) { if (!_wcsicmp(TMK[i].path, p)) return i; if (dir && !_wcsnicmp(TMK[i].path, p, L) && TMK[i].path[L] == L'\\') return i; }
    return -1;
}
static LRESULT treeDraw(NMTVCUSTOMDRAW *cd) {
    HDC dc = cd->nmcd.hdc; RECT rc = cd->nmcd.rc; HTREEITEM it = (HTREEITEM)cd->nmcd.dwItemSpec; int k = (int)cd->nmcd.lItemlParam;
    if (rc.bottom <= rc.top) return CDRF_SKIPDEFAULT;
    int depth = 0; for (HTREEITEM p = it; (p = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_PARENT, (LPARAM)p)); ) depth++;
    UINT st = (UINT)SendMessageW(hTree, TVM_GETITEMSTATE, (WPARAM)it, TVIS_EXPANDED | TVIS_SELECTED);
    int sel = (st & TVIS_SELECTED) != 0, open = (st & TVIS_EXPANDED) != 0;
    int isDir = k == LP_DOCROOT || (k >= 0 && k < NTP && TISDIR[k]);
    COLORREF bg = it == DROPHI ? mix(TH.panel, TH.text, 70) : sel ? TH.accent2 : TH.panel;
    HBRUSH b = CreateSolidBrush(bg); FillRect(dc, &rc, b); DeleteObject(b);
    if (it == DROPHI) { HBRUSH e = CreateSolidBrush(TH.dim); FrameRect(dc, &rc, e); DeleteObject(e); }
    int IND = SC(16), ic = SC(16), cy = (rc.top + rc.bottom) / 2, x = rc.left + SC(6) + depth * IND;
    COLORREF ln = mix(TH.dim, TH.text, 60);
    if (depth > 0) {   /* ㄴ: 부모의 ▸ 칸 가운데에서 내려와 오른쪽으로 · 아래에 형제가 더 있으면 세로줄을 줄 끝까지 이음 (윗단계들의 세로줄도) */
        int px = x - IND + IND / 2;
        lineAt(dc, ln, 1, px, rc.top, px, SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)it) ? rc.bottom : cy);
        HTREEITEM p = it;
        for (int d = depth - 1; d > 0 && (p = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_PARENT, (LPARAM)p)); d--)
            if (SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)p)) { int ax = px - (depth - d) * IND; lineAt(dc, ln, 1, ax, rc.top, ax, rc.bottom); }
        lineAt(dc, ln, 1, px, cy, isDir ? x + SC(3) : x + IND - SC(3), cy);
    }
    if (isDir) {   /* ▸ · ▾ */
        int cx = x + IND / 2, a = SC(3);
        if (open && SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_CHILD, (LPARAM)it)) lineAt(dc, ln, 1, cx, cy + a, cx, rc.bottom);   /* 펼친 폴더: ▾ 에서 첫 줄까지 */
        if (open) { POINT tr[] = {{cx - a - 1, cy - a / 2}, {cx + a + 1, cy - a / 2}, {cx, cy + a}}; polyFill(dc, tr, 3, TH.dim, TH.dim); }
        else { POINT tr[] = {{cx - a / 2, cy - a - 1}, {cx - a / 2, cy + a + 1}, {cx + a, cy}}; polyFill(dc, tr, 3, TH.dim, TH.dim); }
    }
    int ix = x + IND, iy = cy - ic / 2;
    wchar_t txt[MAX_PATH]; TVITEMW tv; tv.mask = TVIF_TEXT; tv.hItem = it; tv.pszText = txt; tv.cchTextMax = MAX_PATH; txt[0] = 0; SendMessageW(hTree, TVM_GETITEMW, 0, (LPARAM)&tv);
    if (isDir) iconFolder(dc, ix, iy, ic, open);
    else iconFile(dc, ix, iy, ic, k >= 0 && k < NTP ? TPATHS[k] : txt);
    int tx = ix + ic + SC(6);
    int mk = k >= 0 && k < NTP ? tmarkOf(TPATHS[k], isDir) : -1, bw = 0;
    if (mk >= 0 && TMK[mk].badge[0] && !isDir) { bw = textW(dc, hFontUI, TMK[mk].badge) + SC(10); textAt(dc, hFontUI, TMK[mk].col, rc.right - bw, rc.top, bw - SC(6), rc.bottom - rc.top, TMK[mk].badge, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX); }
    textAt(dc, hFontUI, mk >= 0 ? TMK[mk].col : k < 0 ? TH.dim : TH.text, tx, rc.top, rc.right - tx - SC(4) - bw, rc.bottom - rc.top, txt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    return CDRF_SKIPDEFAULT;
}
/* ---- 탐색기 마우스: 누름 = 열기 · 폴더는 펼치기/접기 · 누른 채 움직이거나 길게 누르면 (0.45초) 끌어서 옮김 · 코드 칸에 놓으면 경로 ---- */
static int edDropPath(const wchar_t *full, POINT sp); static int edWritable(void);
static int MBSHOT; static void CALLBACK mbarShotT(HWND h, UINT m, UINT_PTR id, DWORD t); static void mbarOpen(int i);
static void edDup(void); static void edMove(int dir); static void edComment(void); static void edEachLine(int mode, const wchar_t *mk); static void edDelLines(void); static void zoomSet(int z);
#define TIMER_HOLD 77
static struct { int down, drag; HTREEITEM it; POINT pt; } TD;
static int treeIsDir(int k) { return k >= 0 && k < NTP && TISDIR[k]; }
static int treeParam(HTREEITEM it) { TVITEMW tv; tv.mask = TVIF_PARAM; tv.hItem = it; tv.lParam = 0; SendMessageW(hTree, TVM_GETITEMW, 0, (LPARAM)&tv); return (int)tv.lParam; }
static void edFocus(void) { if (IsWindowVisible(hEdit) && !(CURD >= 0 && DOCS[CURD].kind)) SetFocus(hEdit); }   /* 그림 · 플러그인 탭은 그대로 */
static void treeOpenItem(int k) {   /* 탐색기에서 고른 줄: 파일 = 열기 · 설명서 = 읽기 전용 */
    if (k >= 0 && k < NTP && fileExists(TPATHS[k])) openFile(TPATHS[k], 0);
    else if (k < 0 && k != LP_DOCROOT && -k - 1 < NDOC) openFile(DOCP[-k - 1], 1);
    else return;
    edFocus();   /* 이미 열린 파일이어도 글자 입력은 코드 칸으로 */
}
static HTREEITEM treeAt(POINT cp) { TVHITTESTINFO ht = {cp, 0, NULL}; return (HTREEITEM)SendMessageW(hTree, TVM_HITTEST, 0, (LPARAM)&ht); }
static HTREEITEM dropTarget(POINT cp, wchar_t *dir) {   /* 놓을 폴더 (빈 곳 = 프로젝트 최상위 · 파일 위 = 그 파일의 폴더) · NULL 이고 dir 이 "" 면 놓을 수 없음 */
    HTREEITEM it = treeAt(cp); dir[0] = 0;
    if (!it) { wcscpy(dir, PROJ); return NULL; }
    int k = treeParam(it); if (k < 0 || k >= NTP) return NULL;
    if (TISDIR[k]) { wcscpy(dir, TPATHS[k]); return it; }
    wcscpy(dir, TPATHS[k]); { wchar_t *q = wcsrchr(dir, L'\\'); if (q) *q = 0; }
    HTREEITEM p = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_PARENT, (LPARAM)it); return p;
}
static void dropHi(HTREEITEM it) { if (it == DROPHI) return; DROPHI = it; InvalidateRect(hTree, NULL, FALSE); }
static void dragEnd(void) { TD.down = TD.drag = 0; KillTimer(hTree, TIMER_HOLD); dropHi(NULL); if (GetCapture() == hTree) ReleaseCapture(); }
static LRESULT CALLBACK treeSub(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref) {
    (void)id; (void)ref;
    switch (msg) {
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        POINT cp = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}; SetFocus(h);
        HTREEITEM it = treeAt(cp); if (!it) return 0;
        TD.down = 1; TD.drag = 0; TD.it = it; TD.pt = cp; SetCapture(h); SetTimer(h, TIMER_HOLD, 450, NULL);
        return 0;
    }
    case WM_TIMER:
        if (wp == TIMER_HOLD) {
            KillTimer(h, TIMER_HOLD);
            int k = treeParam(TD.it);
            if (TD.down && (SELFTEST || (GetKeyState(VK_LBUTTON) & 0x8000)) && k >= 0 && k < NTP) { TD.drag = 1; SetCursor(LoadCursor(NULL, IDC_SIZEALL)); status(L"%ls", T(S_DRAGHINT)); }
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
        if (TD.drag) {
            POINT cp = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}; RECT rc; GetClientRect(h, &rc);
            { POINT sp = cp; ClientToScreen(h, &sp); if (WindowFromPoint(sp) == hEdit) { dropHi(NULL); SetCursor(LoadCursor(NULL, edWritable() ? IDC_UPARROW : IDC_NO)); return 0; } }   /* 코드 칸 위 = 경로 넣기 */
            if (cp.x < 0 || cp.x > rc.right) { dropHi(NULL); SetCursor(LoadCursor(NULL, IDC_NO)); return 0; }
            if (cp.y < SC(12)) SendMessageW(h, WM_VSCROLL, SB_LINEUP, 0); else if (cp.y > rc.bottom - SC(12)) SendMessageW(h, WM_VSCROLL, SB_LINEDOWN, 0);
            wchar_t dir[MAX_PATH]; HTREEITEM t = dropTarget(cp, dir); dropHi(t);
            SetCursor(LoadCursor(NULL, dir[0] ? IDC_SIZEALL : IDC_NO));
            return 0;
        }
        if (TD.down) {
            POINT cp = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int k = treeParam(TD.it);   /* 누른 채 움직이면 바로 끌기 (길게 누르기도 그대로) */
            if ((abs(cp.x - TD.pt.x) > GetSystemMetrics(SM_CXDRAG) * 2 || abs(cp.y - TD.pt.y) > GetSystemMetrics(SM_CYDRAG) * 2) && k >= 0 && k < NTP) { KillTimer(h, TIMER_HOLD); TD.drag = 1; status(L"%ls · %ls", T(S_DRAGHINT), T(S_DROPCODE)); }
            return 0;
        }
        break;
    case WM_SETCURSOR: if (TD.drag) return TRUE; break;
    case WM_LBUTTONUP: {
        POINT cp = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (TD.drag) {
            int k = treeParam(TD.it); wchar_t dir[MAX_PATH]; dropTarget(cp, dir); dragEnd(); status(L"");
            { POINT sp = cp; ClientToScreen(h, &sp); RECT rc; GetClientRect(h, &rc); if (k >= 0 && k < NTP && edDropPath(TPATHS[k], sp)) return 0; if (cp.x < 0 || cp.x > rc.right) return 0; }   /* 코드 칸에 놓음 = 경로 · 탐색기 밖 = 취소 */
            if (dir[0] && k >= 0 && k < NTP) {
                wchar_t src[MAX_PATH], to[MAX_PATH]; wcscpy(src, TPATHS[k]);
                _snwprintf(to, MAX_PATH, L"%ls\\%ls", dir, baseName(src)); to[MAX_PATH - 1] = 0;
                movePath(src, to);
            }
            return 0;
        }
        if (TD.down) {
            HTREEITEM it = TD.it; dragEnd();
            int k = treeParam(it);
            SendMessageW(h, TVM_SELECTITEM, TVGN_CARET, (LPARAM)it); if (it) treeOpenItem(k);
            if (treeIsDir(k) || k == LP_DOCROOT) SendMessageW(h, TVM_EXPAND, TVE_TOGGLE, (LPARAM)it);
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && (TD.down || TD.drag)) { dragEnd(); status(L""); return 0; }
        if (wp == VK_RETURN) {   /* 고른 줄: 파일 = 열기 · 폴더 = 펼치기/접기 */
            HTREEITEM it = (HTREEITEM)SendMessageW(h, TVM_GETNEXTITEM, TVGN_CARET, 0); if (!it) return 0;
            int k = treeParam(it); if (treeIsDir(k) || k == LP_DOCROOT) SendMessageW(h, TVM_EXPAND, TVE_TOGGLE, (LPARAM)it); else treeOpenItem(k);
            return 0;
        }
        break;
    case WM_CHAR: if (wp == L'\r') return 0; break;   /* 삑 소리 없음 */
    case WM_CAPTURECHANGED: if ((HWND)lp != h && (TD.down || TD.drag)) { TD.down = TD.drag = 0; KillTimer(h, TIMER_HOLD); dropHi(NULL); } break;
    }
    return DefSubclassProc(h, msg, wp, lp);
}
static LRESULT CALLBACK TabsProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC wdc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); int W = r.right, H = r.bottom;
        HDC dc = CreateCompatibleDC(wdc); HBITMAP bm = CreateCompatibleBitmap(wdc, W, H); HGDIOBJ ob = SelectObject(dc, bm);
        fillRect(dc, 0, 0, W, H, TH.bg);
        tabsMeasure(dc); tabsEnsure(W);
        for (int i = 0; i < NDOCS; i++) {
            int x = TX[i] - TSCROLL, w = TWD[i]; if (x + w < 0 || x > W) continue;
            int on = i == CURD;
            if (on) fillRect(dc, x, H - SC(3), w, SC(3), TH.accent);
            fileBadge(dc, x + SC(12), (H - SC(14)) / 2, SC(14), DOCS[i].path);
            textAt(dc, hFontUI, on ? TH.text : TH.dim, x + SC(12) + SC(20), 0, w, H, baseName(DOCS[i].path), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            int xx = x + w - SC(26);
            textAt(dc, hFontSmall, DOCS[i].dirty ? TH.text : TH.dim, xx, 0, SC(16), H, DOCS[i].dirty ? L"●" : L"✕", DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        fillRect(dc, 0, H - 1, W, 1, TH.panel2);
        BitBlt(wdc, 0, 0, W, H, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc);
        EndPaint(h, &ps); return 0;
    }
    case WM_LBUTTONDOWN: case WM_MBUTTONUP: {
        int x = GET_X_LPARAM(lp);
        for (int i = 0; i < NDOCS; i++) {
            int tx = TX[i] - TSCROLL; if (x < tx || x >= tx + TWD[i]) continue;
            if (msg == WM_MBUTTONUP || x >= tx + TWD[i] - SC(30)) closeDoc(i); else if (i != CURD) { docStash(); docShow(i); }
            return 0;
        }
        return 0;
    }
    case WM_MOUSEWHEEL: TSCROLL -= GET_WHEEL_DELTA_WPARAM(wp) / 2; if (TSCROLL < 0) TSCROLL = 0; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
/* 상태 줄 (IntelliJ: 왼쪽 = 경로 (프로젝트 › 폴더 › 파일) · 알림 · 오른쪽 = 줄 · 열 · UTF-8 · LF) */
static LRESULT CALLBACK PathProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); int W = r.right, H = r.bottom;
        fillRect(dc, 0, 0, W, H, TH.panel); fillRect(dc, 0, 0, W, 1, TH.line);
        int x = SC(12);
        wchar_t crumb[MAX_PATH * 2] = L"";
        if (PROJ[0]) {
            wcscpy(crumb, baseName(PROJ));
            if (CURD >= 0) {
                const wchar_t *p = DOCS[CURD].path; size_t pl = wcslen(PROJ);
                const wchar_t *rel = DOCS[CURD].ro ? baseName(p) : (!_wcsnicmp(p, PROJ, pl) && p[pl] == L'\\' ? p + pl + 1 : p);
                for (const wchar_t *q = rel; *q; ) { const wchar_t *e = wcschr(q, L'\\'); size_t L = e ? (size_t)(e - q) : wcslen(q); wcscat(crumb, L"  ›  "); wcsncat(crumb, q, L); q = e ? e + 1 : q + L; }
            }
        }
        textAt(dc, hFontUI, TH.dim, x, 0, W, H, crumb, DT_LEFT | DT_VCENTER | DT_SINGLELINE); x += textW(dc, hFontUI, crumb) + SC(24);
        wchar_t right[96] = L"";
        if (CURD >= 0 && DOCS[CURD].kind) { right[0] = 0; }
        else if (CURD >= 0) { CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr); int ln = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax), col = cr.cpMax - (int)SendMessageW(hEdit, EM_LINEINDEX, ln, 0);
            wchar_t lc[48]; _snwprintf(lc, 48, T(S_LNCOL), ln + 1, col + 1); lc[47] = 0; _snwprintf(right, 96, L"%ls     UTF-8     LF", lc); right[95] = 0; }
        int rw = textW(dc, hFontUI, right);
        textAt(dc, hFontUI, TH.dim, W - SC(14) - rw, 0, rw, H, right, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (PLSLOT[0]) { int sw = textW(dc, hFontUI, PLSLOT); rw += sw + SC(24); textAt(dc, hFontUI, TH.text, W - SC(14) - rw, 0, sw, H, PLSLOT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX); }   /* 플러그인 칸 */
        if (STATUS[0] && W - SC(40) - rw > x) textAt(dc, hFontUI, TH.dim, x, 0, W - SC(40) - rw - x, H, STATUS, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        EndPaint(h, &ps); return 0;
    }
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
/* 줄 번호 (IntelliJ: 편집기 색 바탕 · 흐린 번호 · 커서 줄 번호는 밝게 · 오류 줄은 빨강) */
static wchar_t ERRPATH[MAX_PATH], ERRMSG[160]; static int ERRLINE, ERRVER;   /* 실행 중에 난 첫 오류의 줄 · 그때의 글 (ver · 고치면 표시를 거둠 · -1 = 아직 안 연 파일) */
static int errIn(int i) { return ERRLINE > 0 && i >= 0 && i < NDOCS && !_wcsicmp(ERRPATH, DOCS[i].path) && (ERRVER < 0 || ERRVER == DOCS[i].ver); }
static void lintMark(void);
static void errClear(void) { int on = errIn(CURD); ERRLINE = 0; ERRPATH[0] = 0; if (on) lintMark(); if (hGut) InvalidateRect(hGut, NULL, FALSE); }   /* 새로 실행할 때 */
/* 디버거 (아래 「디버거」 부분) — 줄 번호 칸이 쓰는 것을 미리 */
static int DBGPAUSE, DBGLINE; static wchar_t DBGPATH[MAX_PATH];
static int bpAt(const wchar_t *path, int line); static void bpToggle(const wchar_t *path, int line); static int prep(void); static int jdhPath(wchar_t *out);
static LRESULT CALLBACK GutProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC wdc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); int W = r.right, H = r.bottom;
        HDC dc = CreateCompatibleDC(wdc); HBITMAP bm = CreateCompatibleBitmap(wdc, W, H); HGDIOBJ ob = SelectObject(dc, bm);
        fillRect(dc, 0, 0, W, H, TH.bg);
        if (CURD >= 0) {
            int first = (int)SendMessageW(hEdit, EM_GETFIRSTVISIBLELINE, 0, 0), n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0), lh = SC(22 * ZOOM / 100);
            CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr); int cur = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax);
            int err = DOCS[CURD].lintLn > 0 && DOCS[CURD].lintVer == DOCS[CURD].ver ? DOCS[CURD].lintLn - 1 : errIn(CURD) ? ERRLINE - 1 : -1;   /* 실시간 검사 오류가 먼저 */
            int dl = DBGLINE > 0 && !_wcsicmp(DBGPATH, DOCS[CURD].path) ? DBGLINE - 1 : -1;
            for (int i = first; i < n; i++) {
                int ci = (int)SendMessageW(hEdit, EM_LINEINDEX, i, 0); if (ci < 0) break;
                POINTL pt; SendMessageW(hEdit, EM_POSFROMCHAR, (WPARAM)&pt, ci); if (pt.y > H) break;
                wchar_t t[16]; _snwprintf(t, 16, L"%d", i + 1); t[15] = 0;
                if (i == err) fillRect(dc, 0, pt.y, W, lh, mix(TH.bg, CR_RED, 70));
                if (i == dl) fillRect(dc, 0, pt.y, W, lh, mix(TH.bg, CR_YELLOW, 90));
                if (bpAt(DOCS[CURD].path, i + 1) >= 0) { int r = SC(5), cy = pt.y + lh / 2; ellipseLine(dc, SC(4), cy - r, SC(4) + 2 * r, cy + r, CR_RED, 0); HBRUSH rb = CreateSolidBrush(CR_RED); HGDIOBJ ob2 = SelectObject(dc, rb); HGDIOBJ op2 = SelectObject(dc, GetStockObject(NULL_PEN)); Ellipse(dc, SC(4), cy - r, SC(4) + 2 * r, cy + r); SelectObject(dc, ob2); SelectObject(dc, op2); DeleteObject(rb); }
                textAt(dc, hFontCode, i == err ? CR_RED : i == cur ? mix(TH.bg, TH.text, 170) : mix(TH.bg, TH.text, 80), 0, pt.y, W - SC(12), lh, t, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
        }
        BitBlt(wdc, 0, 0, W, H, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc);
        EndPaint(h, &ps); return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: {   /* 줄 번호를 누르면 중단점 (.jb · .jbl 만) */
        if (CURD < 0 || DOCS[CURD].kind || !(extIs(DOCS[CURD].path, L".jb.jbl"))) return 0;
        int y = GET_Y_LPARAM(lp), first = (int)SendMessageW(hEdit, EM_GETFIRSTVISIBLELINE, 0, 0), n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0), lh = SC(22 * ZOOM / 100);
        for (int i = first; i < n; i++) {
            int ci = (int)SendMessageW(hEdit, EM_LINEINDEX, i, 0); if (ci < 0) break;
            POINTL pt; SendMessageW(hEdit, EM_POSFROMCHAR, (WPARAM)&pt, ci);
            if (y >= pt.y && y < pt.y + lh) { bpToggle(DOCS[CURD].path, i + 1); break; }
            if (pt.y > y) break;
        }
        return 0;
    }
    case WM_SETCURSOR: SetCursor(LoadCursor(NULL, IDC_HAND)); return TRUE;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
/* "✖ 파일:줄" → 파일 전체 경로 · 줄 (없으면 0) */
static int parseErr(const wchar_t *line, wchar_t *full, int *ln) {
    wchar_t buf[2048]; wcsncpy(buf, line, 2047); buf[2047] = 0;
    wchar_t *p = wcsstr(buf, L"✖"); if (!p) return 0; p++; while (*p == L' ') p++;
    wchar_t *colon = NULL; for (wchar_t *q = p; *q; q++) if (*q == L':' && iswdigit(q[1])) { wchar_t *e = q + 1; while (iswdigit(*e)) e++; if (*e == L' ' || *e == 0 || *e == L'\r' || *e == L'\n') { colon = q; break; } }
    if (!colon || colon == p) return 0;
    *ln = _wtoi(colon + 1); *colon = 0;
    for (wchar_t *c = p; *c; c++) if (*c == L'/') *c = L'\\';
    if (p[1] == L':') wcsncpy(full, p, MAX_PATH - 1); else _snwprintf(full, MAX_PATH, L"%ls\\%ls", PROJ, p);
    full[MAX_PATH - 1] = 0; return fileExists(full);
}
/* ================= 실시간 문법 검사 (JB) =================
 *   고친 뒤 0.7초 쉬면 뒤에서 jdh check (JB_CHECK_SRC = 저장하지 않은 글 · 실행기는 <이름>-live.exe 로 따로) → 그 파일의 오류 줄 = 빨강 (줄 번호 칸 + 글 바탕)
 *   저장 (Ctrl+S · 모두 저장 · ▶ 전 저장 · 닫을 때 저장) 은 오류가 있으면 막음
 *   검사기를 못 돌리면 (jdh 없음 · 너무 늦음) 막지 않음 — 자동 저장은 검사를 통과한 글만 */
#define TIMER_LINT 8
#define WM_APP_LINT (WM_APP + 3)
typedef struct { wchar_t path[MAX_PATH], proj[MAX_PATH], tmp[MAX_PATH]; wchar_t *cmd, *env; char *text; DWORD n; int ver; DWORD waitMs; } LintJob;
typedef struct { wchar_t path[MAX_PATH]; int ver, ran; wchar_t *out; } LintRes;
static volatile LONG LINTBUSY; static int LINTAGAIN, LINTMARKED = -1;
static int lintable(int i) {
    if (i < 0 || i >= NDOCS || DOCS[i].kind || DOCS[i].ro || !PROJ[0] || langOf(DOCS[i].path) != LG_JB) return 0;
    if (SELFTEST && !GetEnvironmentVariableW(L"JDH_LINTTEST", NULL, 0)) return 0;   /* 자체 시험은 따로 켤 때만 (저장마다 검사하면 느려짐) */
    size_t pl = wcslen(PROJ); return !_wcsnicmp(DOCS[i].path, PROJ, pl) && DOCS[i].path[pl] == L'\\';
}
static LintJob *lintJob(int i, const wchar_t *tmpName, DWORD waitMs, int nowait) {   /* nowait: 실행기를 컴파일해야 하면 검사하지 않고 바로 돌아옴 (저장이 멈추지 않게) */
    wchar_t jdh[MAX_PATH]; _snwprintf(jdh, MAX_PATH, L"%ls\\jdh.exe", BINDIR); jdh[MAX_PATH - 1] = 0; if (!fileExists(jdh)) return NULL;
    if (i == CURD) docStash();
    LintJob *j = calloc(1, sizeof *j); wcscpy(j->path, DOCS[i].path); wcscpy(j->proj, PROJ); j->ver = DOCS[i].ver; j->waitMs = waitMs;
    j->text = wideToUtf8(DOCS[i].text ? DOCS[i].text : L"", &j->n);
    _snwprintf(j->tmp, MAX_PATH, L"%ls\\build\\jdh\\%ls", PROJ, tmpName); j->tmp[MAX_PATH - 1] = 0;
    const wchar_t *rel = DOCS[i].path + wcslen(PROJ) + 1;
    size_t cl = wcslen(jdh) + wcslen(PROJ) + wcslen(rel) + 32; j->cmd = malloc(cl * sizeof(wchar_t)); _snwprintf(j->cmd, cl, L"\"%ls\" check \"%ls\" \"%ls\"", jdh, PROJ, rel); j->cmd[cl - 1] = 0;
    envGuard();   /* 지금 환경 + PATH 앞에 bin + JB_CHECK_SRC="경로|build/jdh/임시" (실행기는 프로젝트 폴더에서 돎) */
    wchar_t *cur = GetEnvironmentStringsW(); size_t cn = 0; while (cur[cn] || cur[cn + 1]) cn++; cn += 1;
    wchar_t add[MAX_PATH * 2 + 64]; _snwprintf(add, MAX_PATH * 2 + 64, L"JB_CHECK_SRC=%ls|build/jdh/%ls", rel, tmpName); add[MAX_PATH * 2 + 63] = 0;
    for (wchar_t *q = add; *q; q++) if (*q == L'\\') *q = L'/';
    size_t an = wcslen(add); j->env = malloc((cn + an + 32) * sizeof(wchar_t)); size_t o = 0;
    for (wchar_t *e = cur; *e; e += wcslen(e) + 1) { if (!_wcsnicmp(e, L"JB_CHECK_", 9) || !_wcsnicmp(e, L"JDH_RUN_", 8)) continue; size_t k = wcslen(e) + 1; memcpy(j->env + o, e, k * sizeof(wchar_t)); o += k; }
    memcpy(j->env + o, add, (an + 1) * sizeof(wchar_t)); o += an + 1; if (nowait) { wcscpy(j->env + o, L"JB_CHECK_NOWAIT=1"); o += 18; } j->env[o] = 0;
    FreeEnvironmentStringsW(cur);
    return j;
}
static LintRes *lintRun(LintJob *j) {   /* 뒤 스레드에서도 씀 (전역을 건드리지 않음) */
    LintRes *r = calloc(1, sizeof *r); wcscpy(r->path, j->path); r->ver = j->ver;
    wchar_t d[MAX_PATH]; _snwprintf(d, MAX_PATH, L"%ls\\build", j->proj); d[MAX_PATH - 1] = 0; CreateDirectoryW(d, NULL); wcscat(d, L"\\jdh"); CreateDirectoryW(d, NULL);
    HANDLE f = CreateFileW(j->tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(f, j->text, j->n, &w, NULL); CloseHandle(f); }
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE}; HANDLE rd = NULL, wr = NULL;
    if (f != INVALID_HANDLE_VALUE && CreatePipe(&rd, &wr, &sa, 0)) {
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
        STARTUPINFOW si; ZeroMemory(&si, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = nul;
        PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof pi);
        HANDLE job = CreateJobObjectW(NULL, NULL);   /* 늦으면 jdh 가 띄운 실행기까지 한꺼번에 끝냄 */
        if (job) { JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; ZeroMemory(&li, sizeof li); li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li); }
        if (CreateProcessW(NULL, j->cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT, j->env, j->proj, &si, &pi)) {
            if (job) AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); CloseHandle(wr); wr = NULL;
            char *out = malloc(65536); DWORD on = 0, t0 = GetTickCount(); int done = 0;
            for (;;) {
                DWORD av = 0; while (PeekNamedPipe(rd, NULL, 0, NULL, &av, NULL) && av) { char tmp[4096]; DWORD n = 0; if (!ReadFile(rd, tmp, av < sizeof tmp ? av : sizeof tmp, &n, NULL) || !n) break; if (on + n < 65535) { memcpy(out + on, tmp, n); on += n; } }
                if (done) break;
                if (WaitForSingleObject(pi.hProcess, 20) == WAIT_OBJECT_0) { done = 1; continue; }   /* 끝남 → 남은 출력을 한 번 더 읽고 */
                if (GetTickCount() - t0 > j->waitMs) { if (job) TerminateJobObject(job, 1); else TerminateProcess(pi.hProcess, 1); break; }
            }
            { DWORD ec = 0; if (done && GetExitCodeProcess(pi.hProcess, &ec) && ec == 3 && strstr((out[on] = 0, out), "검사 미룸")) done = 0; }   /* 실행기가 아직 없음 = 검사 못 함 */
            r->ran = done; out[on] = 0;
            int m = MultiByteToWideChar(CP_UTF8, 0, out, (int)on + 1, NULL, 0); r->out = malloc((m + 1) * sizeof(wchar_t)); MultiByteToWideChar(CP_UTF8, 0, out, (int)on + 1, r->out, m); r->out[m] = 0;
            free(out); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
        if (wr) CloseHandle(wr); CloseHandle(rd); if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul); if (job) CloseHandle(job);
    }
    DeleteFileW(j->tmp);
    free(j->cmd); free(j->env); free(j->text); free(j);
    return r;
}
static DWORD WINAPI lintThread(LPVOID a) { LintRes *r = lintRun((LintJob *)a); InterlockedExchange(&LINTBUSY, 0); PostMessageW(hMain, WM_APP_LINT, 0, (LPARAM)r); return 0; }
/* 오류 줄의 글 바탕을 빨갛게 (TOM · 되돌리기 기록에 남기지 않음) — 앞에 칠한 것은 지움 */
static void lintMark(void) {
    if (!hEdit || !TDOC || CURD < 0 || DOCS[CURD].kind) return;
    int want = lintable(CURD) && DOCS[CURD].lintLn > 0 ? DOCS[CURD].lintLn - 1 : errIn(CURD) ? ERRLINE - 1 : -1;   /* 문법 오류가 먼저 · 없으면 실행 중에 난 오류 */
    /* 빨간 줄일 때 친 글자는 빨간 배경을 물려받고, 지운 뒤에도 입력 위치 서식에 남아 다음에 친 글자가 빨개짐 (오류 없음인데 'Pos' 만 빨감)
       → 이른 return 없이 늘 문서 전체 배경을 지우고 입력 위치 서식도 지움 */
    COLORING = 1; DWORD em = (DWORD)SendMessageW(hEdit, EM_SETEVENTMASK, 0, 0); long fz = 0;
    TDOC->lpVtbl->Undo(TDOC, tomSuspend, NULL); TDOC->lpVtbl->Freeze(TDOC, &fz);
    GETTEXTLENGTHEX gl = {GTL_NUMCHARS | GTL_PRECISE, 1200}; long all = (long)SendMessageW(hEdit, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    ITextRange *r = NULL; ITextFont *f = NULL;
    if (SUCCEEDED(TDOC->lpVtbl->Range(TDOC, 0, all, &r)) && r) { if (SUCCEEDED(r->lpVtbl->GetFont(r, &f)) && f) { f->lpVtbl->SetBackColor(f, -9999997 /* tomAutoColor */); f->lpVtbl->Release(f); } r->lpVtbl->Release(r); }
    LINTMARKED = -1;
    int n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0);
    if (want >= 0 && want < n) {
        long a = (long)SendMessageW(hEdit, EM_LINEINDEX, want, 0), b = want + 1 < n ? (long)SendMessageW(hEdit, EM_LINEINDEX, want + 1, 0) : all;
        if (b > a && SUCCEEDED(TDOC->lpVtbl->Range(TDOC, a, b, &r)) && r) { if (SUCCEEDED(r->lpVtbl->GetFont(r, &f)) && f) { f->lpVtbl->SetBackColor(f, (long)mix(TH.bg, CR_RED, 95)); f->lpVtbl->Release(f); } r->lpVtbl->Release(r); }
        LINTMARKED = want;
    }
    TDOC->lpVtbl->Unfreeze(TDOC, &fz); TDOC->lpVtbl->Undo(TDOC, tomResume, NULL);
    { CHARRANGE cs; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cs);   /* 입력 위치 (빈 선택) 의 배경 서식 = 자동 — 다음에 치는 글자가 빨간 배경을 물려받지 않게 */
      if (cs.cpMin == cs.cpMax) { CHARFORMAT2W cf; ZeroMemory(&cf, sizeof cf); cf.cbSize = sizeof cf; cf.dwMask = CFM_BACKCOLOR; cf.dwEffects = CFE_AUTOBACKCOLOR; SendMessageW(hEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf); } }
    SendMessageW(hEdit, EM_SETEVENTMASK, 0, em); COLORING = 0;
    if (hGut) InvalidateRect(hGut, NULL, FALSE);
}
/* 결과 → 그 문서 (돌려줌: 오류 줄 · 0 = 없음 · -1 = 검사 못 함) */
static int lintApply(LintRes *r) {
    int i = -1; for (int k = 0; k < NDOCS; k++) if (!_wcsicmp(DOCS[k].path, r->path)) i = k;
    int ln = -1;
    if (i >= 0 && r->ran && r->out) {
        ln = 0; wchar_t msg[160] = L"";
        for (wchar_t *s = r->out, *nx; s && *s; s = nx) {
            nx = wcschr(s, L'\n'); if (nx) *nx++ = 0;
            wchar_t full[MAX_PATH]; int l = 0;
            if (wcsstr(s, L"✖") && parseErr(s, full, &l) && l > 0 && !_wcsicmp(full, r->path)) {
                wchar_t *m = wcsstr(s, L"  "); m = m ? m + 2 : L""; while (*m == L' ') m++;
                size_t ml = wcslen(m); while (ml && (m[ml - 1] == L'\r' || m[ml - 1] == L' ')) m[--ml] = 0;
                wcsncpy(msg, m, 159); msg[159] = 0; ln = l; break;
            }
        }
        if (DOCS[i].ver == r->ver) {
            int was = DOCS[i].lintLn; DOCS[i].lintVer = r->ver; DOCS[i].lintLn = ln; wcscpy(DOCS[i].lintMsg, msg);
            if (i == CURD) { lintMark(); if (ln > 0) status(T(S_LINT_ERR), baseName(DOCS[i].path), ln, msg); else if (was > 0) status(T(S_LINT_OK), baseName(DOCS[i].path)); }
            if (SELFTEST) logLine(L"[selftest] lint %ls %d", baseName(DOCS[i].path), ln);
        }
    }
    free(r->out); free(r); return ln;
}
static void lintStart(int i) {
    if (!lintable(i) || DOCS[i].lintVer == DOCS[i].ver) return;
    if (InterlockedCompareExchange(&LINTBUSY, 1, 0)) { LINTAGAIN = 1; return; }   /* 검사 중이면 끝난 뒤 한 번 더 */
    LintJob *j = lintJob(i, L"live.jb", 300000, 0); if (!j) { LINTBUSY = 0; return; }   /* 처음 한 번은 실행기를 만드느라 오래 걸림 */
    HANDLE t = CreateThread(NULL, 0, lintThread, j, 0, NULL); if (t) CloseHandle(t); else { free(j->cmd); free(j->env); free(j->text); free(j); LINTBUSY = 0; }
}
static void lintDone(LintRes *r) { lintApply(r); if (LINTAGAIN) { LINTAGAIN = 0; lintStart(CURD); } else if (ASPEND) { ASPEND = 0; autosaveNow(); } }
/* 저장 직전: 지금 글을 검사한 결과가 없으면 기다려서 검사 (≤ waitMs · 넘으면 -1 = 막지 않음) */
static int lintNow(int i, DWORD waitMs) {
    if (!lintable(i)) return 0;
    if (i == CURD) docStash();
    if (DOCS[i].lintVer == DOCS[i].ver) return DOCS[i].lintLn;
    DWORD t0 = GetTickCount(); while (LINTBUSY && GetTickCount() - t0 < waitMs) Sleep(20);   /* 뒤에서 도는 검사와 실행기 (-live.exe) 를 같이 쓰지 않게 */
    if (LINTBUSY) return -1;
    if (DOCS[i].lintVer == DOCS[i].ver) return DOCS[i].lintLn;
    DWORD used = GetTickCount() - t0, left = used + 1500 < waitMs ? waitMs - used : 1500;
    LintJob *j = lintJob(i, L"live-save.jb", left, waitMs <= LINT_SAVE_MS); if (!j) return 0;
    InterlockedExchange(&LINTBUSY, 1); HCURSOR oc = SetCursor(LoadCursor(NULL, IDC_WAIT));
    LintRes *r = lintRun(j); SetCursor(oc); LINTBUSY = 0;
    return lintApply(r);
}
static void lintShown(int i) {   /* 탭을 보일 때: SetWindowText 로 서식이 지워졌으니 다시 칠함 */
    LINTMARKED = -1; if (ERRVER < 0 && errIn(i)) ERRVER = DOCS[i].ver;
    if (errIn(i)) { lintMark(); status(T(S_LINT_ERR), baseName(ERRPATH), ERRLINE, ERRMSG); }
    if (!lintable(i)) return;
    if (DOCS[i].lintVer == DOCS[i].ver) { lintMark(); if (DOCS[i].lintLn > 0) status(T(S_LINT_ERR), baseName(DOCS[i].path), DOCS[i].lintLn, DOCS[i].lintMsg); }   /* 탭을 열 때 새로 검사하지 않음 (저장할 때만) */
}
/* ================= 실행 (run.bat · jdh) — 출력은 로그 칸으로 ================= */
static DWORD WINAPI readerThread(LPVOID arg) {
    HANDLE rd = (HANDLE)arg; char buf[4096]; char carry[8]; int nc = 0; DWORD got;
    while (ReadFile(rd, buf, sizeof buf - 8, &got, NULL) && got) {
        /* UTF-8 이 조각 사이에서 끊기면 남은 바이트를 다음에 붙임 */
        char *all = malloc(got + nc + 1); memcpy(all, carry, nc); memcpy(all + nc, buf, got); int n = got + nc; nc = 0;
        int cut = n; for (int k = 1; k <= 3 && k <= n; k++) { unsigned char c = (unsigned char)all[n - k]; if ((c & 0xC0) == 0x80) continue; if (c >= 0xC0) { int need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2; if (need > k) cut = n - k; } break; }
        nc = n - cut; memcpy(carry, all + cut, nc);
        int m = MultiByteToWideChar(CP_UTF8, 0, all, cut, NULL, 0); wchar_t *w = malloc((m * 2 + 1) * sizeof(wchar_t)), *t = malloc((m + 1) * sizeof(wchar_t));
        MultiByteToWideChar(CP_UTF8, 0, all, cut, t, m); free(all);
        int o = 0; for (int i = 0; i < m; i++) { if (t[i] == L'\r') continue; if (t[i] == L'\n') w[o++] = L'\r'; w[o++] = t[i]; } w[o] = 0; free(t);
        PostMessageW(hMain, WM_APP_OUT, 0, (LPARAM)w);
    }
    CloseHandle(rd);
    DWORD code = 1; if (childProc) { WaitForSingleObject(childProc, INFINITE); GetExitCodeProcess(childProc, &code); }
    PostMessageW(hMain, WM_APP_END, code, 0);
    return 0;
}
/* 프로젝트 폴더에서 명령을 띄움 (창 없이 · 출력은 파이프) — 자식까지 같이 끄려고 작업 개체 (Job) 에 넣음 */
static HANDLE hChildIn;   /* 디버그 실행일 때 자식의 표준 입력 (명령을 씀) */
static int DBGON;          /* 디버그 실행 중 */
static int startChildEx(const wchar_t *cmdline, const wchar_t *label, int withIn);
static int startChild(const wchar_t *cmdline, const wchar_t *label) { return startChildEx(cmdline, label, 0); }
static int epBufs(wchar_t **e, wchar_t **o) {   /* 실행 때 PATH 앞에 bin 을 붙이는 버퍼 (32768 · 30000 글자) — 처음 실행할 때 잡음 (늘 들고 있던 375 KB) */
    static wchar_t *E, *O; if (!E) E = malloc(32768 * sizeof *E); if (!O) O = malloc(30000 * sizeof *O); *e = E; *o = O; return E && O;
}
static int startChildEx(const wchar_t *cmdline, const wchar_t *label, int withIn) {
    if (childProc) { status(L"%ls", T(S_BUSY)); return 0; }
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE}; HANDLE rd, wr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return 0;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = INVALID_HANDLE_VALUE, inR = NULL;
    if (withIn) { HANDLE inW; if (!CreatePipe(&inR, &inW, &sa, 0)) { CloseHandle(rd); CloseHandle(wr); return 0; } SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0); hChildIn = inW; nul = inR; }
    else nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    STARTUPINFOW si; ZeroMemory(&si, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = nul;
    PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof pi);
    /* 자식이 jdh 를 찾도록 PATH 앞에 bin 폴더 · 언어 */
    wchar_t *envPath, *old; if (!epBufs(&envPath, &old)) return 0; DWORD on = GetEnvironmentVariableW(L"PATH", old, 30000); if (on >= 30000) on = 0; old[on] = 0;
    _snwprintf(envPath, 32768, L"%ls;%ls", BINDIR, old); envPath[32767] = 0; SetEnvironmentVariableW(L"PATH", envPath);
    SetEnvironmentVariableW(L"JDH_NOPAUSE", L"1");   /* run.bat 이 끝에 키를 기다리지 않게 (두 번 눌러 연 창에서만 기다림) */
    wchar_t *cl = _wcsdup(cmdline);
    envGuard(); BOOL ok = CreateProcessW(NULL, cl, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, PROJ, &si, &pi);
    free(cl); SetEnvironmentVariableW(L"PATH", old); SetEnvironmentVariableW(L"JDH_NOPAUSE", NULL);
    CloseHandle(wr); if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) { CloseHandle(rd); if (hChildIn) { CloseHandle(hChildIn); hChildIn = NULL; } logLine(T(S_FAILRUN), cmdline); return 0; }
    childJob = CreateJobObjectW(NULL, NULL);
    if (childJob) { JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; ZeroMemory(&li, sizeof li); li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(childJob, JobObjectExtendedLimitInformation, &li, sizeof li); AssignProcessToJobObject(childJob, pi.hProcess); }
    ResumeThread(pi.hThread); CloseHandle(pi.hThread);
    childProc = pi.hProcess; childStart = GetTickCount(); errClear();
    logLine(T(S_RUNNING), label);
    enableButtons();
    HANDLE th = CreateThread(NULL, 0, readerThread, rd, 0, NULL); if (th) CloseHandle(th);
    return 1;
}
/* 따로 창 (설정 「실행 콘솔을 따로 창으로」): 새 콘솔 창으로 띄움 · 출력은 그 창에 (로그 칸에는 시작 · 끝만) · 끝나면 그 창이 키를 기다림 (JDH_NOPAUSE 없음) · ■ 는 Job 으로 끔 */
static DWORD WINAPI waitThread(LPVOID arg) { HANDLE p = (HANDLE)arg; WaitForSingleObject(p, INFINITE); DWORD code = 1; GetExitCodeProcess(p, &code); PostMessageW(hMain, WM_APP_END, code, 0); return 0; }
static int startConsole(const wchar_t *cmdline, const wchar_t *label) {
    if (childProc) { status(L"%ls", T(S_BUSY)); return 0; }
    wchar_t *envPath, *old; if (!epBufs(&envPath, &old)) return 0; DWORD on = GetEnvironmentVariableW(L"PATH", old, 30000); if (on >= 30000) on = 0; old[on] = 0;
    _snwprintf(envPath, 32768, L"%ls;%ls", BINDIR, old); envPath[32767] = 0; SetEnvironmentVariableW(L"PATH", envPath);
    STARTUPINFOW si; ZeroMemory(&si, sizeof si); si.cb = sizeof si; PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof pi);
    wchar_t *cl = _wcsdup(cmdline);
    envGuard(); BOOL ok = CreateProcessW(NULL, cl, NULL, NULL, FALSE, CREATE_NEW_CONSOLE | CREATE_SUSPENDED, NULL, PROJ, &si, &pi);
    free(cl); SetEnvironmentVariableW(L"PATH", old);
    if (!ok) { logLine(T(S_FAILRUN), cmdline); return 0; }
    childJob = CreateJobObjectW(NULL, NULL);
    if (childJob) { JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; ZeroMemory(&li, sizeof li); li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(childJob, JobObjectExtendedLimitInformation, &li, sizeof li); AssignProcessToJobObject(childJob, pi.hProcess); }
    ResumeThread(pi.hThread); CloseHandle(pi.hThread);
    childProc = pi.hProcess; childStart = GetTickCount(); errClear();
    logLine(T(S_CONSOLE), label);
    enableButtons();
    HANDLE th = CreateThread(NULL, 0, waitThread, pi.hProcess, 0, NULL); if (th) CloseHandle(th);
    return 1;
}
/* ================= 디버거 (실행기 --debug · 웹 판의 디버거와 같은 규칙) =================
 *   줄 번호 칸을 누르면 중단점 (.jb · .jbl · 빨간 점) · 🐞 = jdh run --debug (표준 입력으로 "bp 파일 줄" … "go") · 멈추면 실행기가 "@@JBDBG pause 파일\t줄" · "var 이름\t형식\t값" · "wait"
 *   → 그 파일 · 줄로 가서 노란 띠 · 변수는 로그 칸 · 실행 창 머리에 ▶ 계속 (F8) · ⤼ 다음 줄 (F10) · ↘ 들어가기 (F11) · ↗ 나가기 (Shift+F11) · ■ 정지 */
typedef struct { wchar_t path[MAX_PATH]; int line; } BpN;
static BpN BPN[256]; static int NBPN;
static int DBGPAUSE, DBGLINE; static wchar_t DBGPATH[MAX_PATH];
static void relOf(const wchar_t *full, char *out, int n) {   /* 프로젝트 기준 경로 (/ 로 · UTF-8) */
    size_t L = wcslen(PROJ); const wchar_t *r = !_wcsnicmp(full, PROJ, L) && full[L] == L'\\' ? full + L + 1 : full;
    WideCharToMultiByte(CP_UTF8, 0, r, -1, out, n, NULL, NULL); for (char *q = out; *q; q++) if (*q == '\\') *q = '/';
}
static void dbgSend(const char *line) { if (!hChildIn) return; DWORD w; WriteFile(hChildIn, line, (DWORD)strlen(line), &w, NULL); WriteFile(hChildIn, "\n", 1, &w, NULL); }
static void dbgSendBp(const wchar_t *path, int line, int on) { char r[MAX_PATH * 3], b[MAX_PATH * 3 + 32]; relOf(path, r, sizeof r); snprintf(b, sizeof b, "%s %s %d", on ? "bp" : "unbp", r, line); dbgSend(b); }
static int bpAt(const wchar_t *path, int line) { for (int i = 0; i < NBPN; i++) if (BPN[i].line == line && !_wcsicmp(BPN[i].path, path)) return i; return -1; }
static void bpToggle(const wchar_t *path, int line) {
    int k = bpAt(path, line);
    if (k >= 0) { BPN[k] = BPN[--NBPN]; if (DBGON) dbgSendBp(path, line, 0); }
    else if (NBPN < 256) { wcsncpy(BPN[NBPN].path, path, MAX_PATH - 1); BPN[NBPN].line = line; NBPN++; if (DBGON) dbgSendBp(path, line, 1); }
    if (hGut) InvalidateRect(hGut, NULL, FALSE);
}
static void dbgButtons(void) { for (int b = B_DCONT; b <= B_DOUT; b++) { ShowWindow(hBtn[b], DBGON && LOGV && SIDEMAX != 2 ? SW_SHOW : SW_HIDE); EnableWindow(hBtn[b], DBGPAUSE); } }
static void dbgGo(const char *cmd) { if (!DBGON || !DBGPAUSE) return; DBGPAUSE = 0; DBGLINE = 0; dbgButtons(); if (hGut) InvalidateRect(hGut, NULL, FALSE); dbgSend(cmd); }
static void cmdDebug(void) {
    if (!prep()) return;
    wchar_t jdh[MAX_PATH], cmd[MAX_PATH * 3]; if (!jdhPath(jdh)) return;
    _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" run \"%ls\" --debug", jdh, PROJ); cmd[MAX_PATH * 3 - 1] = 0;
    DBGPAUSE = 0; DBGLINE = 0;
    plFire(JDH_EV_RUN, PROJ); runEnvApply(1);
    int ok = startChildEx(cmd, L"jdh run --debug", 1); runEnvApply(0);
    if (!ok) return;
    DBGON = 1; dbgButtons();
    for (int i = 0; i < NBPN; i++) dbgSendBp(BPN[i].path, BPN[i].line, 1);
    dbgSend("go");
}
static void gotoLine(int ln);
/* 실행기가 보낸 한 줄 (@@JBDBG …) */
static void dbgLine(const wchar_t *l) {
    if (!wcsncmp(l, L"pause ", 6)) {
        wchar_t f[MAX_PATH]; const wchar_t *tab = wcschr(l + 6, L'\t'); if (!tab) return;
        size_t n = tab - (l + 6); if (n >= MAX_PATH - 1) n = MAX_PATH - 2; wcsncpy(f, l + 6, n); f[n] = 0; for (wchar_t *q = f; *q; q++) if (*q == L'/') *q = L'\\';
        _snwprintf(DBGPATH, MAX_PATH, L"%ls\\%ls", PROJ, f); DBGPATH[MAX_PATH - 1] = 0; DBGLINE = _wtoi(tab + 1);
        logLine(T(S_PAUSED), f, DBGLINE);
        if (openFile(DBGPATH, 0) >= 0) gotoLine(DBGLINE);
        if (hGut) InvalidateRect(hGut, NULL, FALSE);
    } else if (!wcsncmp(l, L"var ", 4)) {
        wchar_t nm[256] = L"", ty[64] = L""; const wchar_t *a = l + 4, *t1 = wcschr(a, L'\t'), *t2 = t1 ? wcschr(t1 + 1, L'\t') : NULL; if (!t1 || !t2) return;
        size_t n1 = t1 - a; if (n1 > 255) n1 = 255; wcsncpy(nm, a, n1); nm[n1] = 0; size_t n2 = t2 - t1 - 1; if (n2 > 63) n2 = 63; wcsncpy(ty, t1 + 1, n2); ty[n2] = 0;
        logLine(L"    %ls (%ls) = %ls", nm, ty, t2 + 1);
    } else if (!wcscmp(l, L"wait")) { DBGPAUSE = 1; dbgButtons(); SetForegroundWindow(hMain); }
}
/* 디버그 실행의 출력: 줄로 모아 @@JBDBG 줄은 디버거로 · 나머지는 로그 칸으로 (보통 실행은 받은 대로 바로) */
static wchar_t *DBGCARRY;
static void dbgOut(wchar_t *w) {
    size_t cl = DBGCARRY ? wcslen(DBGCARRY) : 0, wl = wcslen(w); wchar_t *all = malloc((cl + wl + 1) * sizeof(wchar_t));
    if (cl) memcpy(all, DBGCARRY, cl * sizeof(wchar_t)); memcpy(all + cl, w, (wl + 1) * sizeof(wchar_t)); free(DBGCARRY); DBGCARRY = NULL;
    wchar_t *p = all;
    for (;;) {
        wchar_t *e = wcschr(p, L'\n'); if (!e) break;
        wchar_t keep = e[1]; e[1] = 0;
        if (!wcsncmp(p, L"@@JBDBG ", 8)) { wchar_t *z = e; while (z > p && (*z == L'\n' || *z == L'\r')) *z-- = 0; dbgLine(p + 8); }
        else logAppend(p);
        e[1] = keep; p = e + 1;
    }
    if (*p) { if (!wcsncmp(p, L"@@JBDBG", wcslen(p) < 7 ? wcslen(p) : 7)) DBGCARRY = _wcsdup(p); else logAppend(p); }
    free(all);
}
/* 셸 열기: 프로젝트 폴더에서 새 콘솔 창 (cmd) — PATH 앞에 JDH 의 bin (jdh 를 바로 씀) · 창 제목에 프로젝트 이름 · 끝내는 것은 그 창 (■ 와 상관없음) */
static void cmdShell(void) {
    if (!PROJ[0]) { status(L"%ls", T(S_NOPROJ)); return; }
    wchar_t cmdexe[MAX_PATH], cmd[MAX_PATH * 2]; GetSystemDirectoryW(cmdexe, MAX_PATH); wcscat(cmdexe, L"\\cmd.exe");
    _snwprintf(cmd, MAX_PATH * 2, L"\"%ls\" /k \"title JawBreaker Shell - %ls & chcp 65001 >nul\"", cmdexe, baseName(PROJ)); cmd[MAX_PATH * 2 - 1] = 0;
    wchar_t *envPath, *old; if (!epBufs(&envPath, &old)) return; DWORD on = GetEnvironmentVariableW(L"PATH", old, 30000); if (on >= 30000) on = 0; old[on] = 0;
    _snwprintf(envPath, 32768, L"%ls;%ls", BINDIR, old); envPath[32767] = 0; SetEnvironmentVariableW(L"PATH", envPath);
    STARTUPINFOW si; ZeroMemory(&si, sizeof si); si.cb = sizeof si; PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof pi);
    envGuard(); BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, PROJ, &si, &pi);
    SetEnvironmentVariableW(L"PATH", old);
    if (!ok) { logLine(T(S_FAILRUN), L"cmd.exe"); return; }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
}
static int anyDirtyDoc(void) { if (CURD >= 0) docStash(); for (int i = 0; i < NDOCS; i++) if (DOCS[i].dirty) return 1; return 0; }
static int jdhPath(wchar_t *out) { _snwprintf(out, MAX_PATH, L"%ls\\jdh.exe", BINDIR); out[MAX_PATH - 1] = 0; if (!fileExists(out)) { logLine(L"%ls", T(S_NOJDH)); return 0; } return 1; }
static int prep(void) { if (!PROJ[0]) { status(L"%ls", T(S_NOPROJ)); return 0; } acClose(); return saveAll(); }
static void runJdhCmd(const wchar_t *args, const wchar_t *label) {
    if (!prep()) return;
    wchar_t jdh[MAX_PATH], cmd[MAX_PATH * 3]; if (!jdhPath(jdh)) return;
    _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" %ls \"%ls\"", jdh, args, PROJ); cmd[MAX_PATH * 3 - 1] = 0;
    startChild(cmd, label);
}
static void cmdRun0(void);
static int RUNCOMP;   /* ▶ 실행 = 컴파일된 코드 (jdh run 이 JDH_COMPILE 을 봄 · 사용자가 JDH_COMPILE 을 정해 두었으면 그대로) */
static void cmdRun(void) { cmdRun0(); runEnvApply(0); if (RUNCOMP) { SetEnvironmentVariableW(L"JDH_COMPILE", NULL); RUNCOMP = 0; } }
static void cmdRun0(void) {
    if (CFG.askRun && anyDirtyDoc() && !SELFTEST && MessageBoxW(hMain, T(S_ASKRUN), L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    if (!prep()) return;
    int was = childProc != NULL; plFire(JDH_EV_RUN, PROJ);
    if (!was) { RUNTAB[0] = 0; for (int i = 0; i < NRENV; i++) if (!wcscmp(RENV[i].n, L"JDH_RUN_EMBED") && CURD >= 0 && DOCS[CURD].kind) wcscpy(RUNTAB, DOCS[CURD].path); }
    runEnvApply(1);   /* 플러그인의 JDH_RUN_* (Emulator 등) — cmdRun 이 끝에 뺌 */
    { wchar_t jc[8]; if (!GetEnvironmentVariableW(L"JDH_COMPILE", jc, 8)) { SetEnvironmentVariableW(L"JDH_COMPILE", L"1"); RUNCOMP = 1; } }
    wchar_t bat[MAX_PATH], cmd[MAX_PATH * 3], cmdexe[MAX_PATH];
    _snwprintf(bat, MAX_PATH, L"%ls\\server.bat", PROJ); bat[MAX_PATH - 1] = 0;   /* 서버로 지정된 프로젝트 = server.bat · 그 밖은 run.bat */
    if (!fileExists(bat)) { _snwprintf(bat, MAX_PATH, L"%ls\\run.bat", PROJ); bat[MAX_PATH - 1] = 0; }
    if (!fileExists(bat)) {
        wchar_t emb0[8]; if (CFG.sepCon && !SELFTEST && !GetEnvironmentVariableW(L"JDH_RUN_EMBED", emb0, 8)) {   /* run.bat 이 없는 예전 프로젝트: jdh run 뒤에 pause (창이 바로 닫히지 않게) */
            wchar_t jdh[MAX_PATH]; if (!jdhPath(jdh)) return; GetSystemDirectoryW(cmdexe, MAX_PATH); wcscat(cmdexe, L"\\cmd.exe");
            _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" /c \"\"%ls\" run \"%ls\" & pause\"", cmdexe, jdh, PROJ); cmd[MAX_PATH * 3 - 1] = 0; startConsole(cmd, L"jdh run"); return;
        }
        runJdhCmd(L"run", L"jdh run"); return;
    }
    GetSystemDirectoryW(cmdexe, MAX_PATH); wcscat(cmdexe, L"\\cmd.exe");
    _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" /c \"\"%ls\"\"", cmdexe, bat); cmd[MAX_PATH * 3 - 1] = 0;
    { wchar_t emb[8]; int embed = GetEnvironmentVariableW(L"JDH_RUN_EMBED", emb, 8) > 0;   /* Emulator 탭에 끼우는 실행은 콘솔 창 없이 (로그 칸) — 따로 창이면 콘솔이 앞으로 나와 탭 화면이 위로 밀리고 · 끝난 뒤 키를 기다리는 콘솔이 실행마다 쌓였음 */
      if (CFG.sepCon && !SELFTEST && !embed) startConsole(cmd, baseName(bat)); else startChild(cmd, baseName(bat)); }
}
/* ================= 설정 → 「플러그인 적용」 (0.9.3 격자 · 0.9.5a: 켜기 · 끄기 · 제거가 여기로) =================
 *   칸 = 플러그인 폴더의 플러그인 (PLG · 위계 차례) · 누르면 켜짐 ↔ 꺼짐 (오른쪽 클릭 · 화살표 = 고르기만) · 켜진 칸 = 강조 테두리
 *   「제거」 = 고른 칸: 불러온 것은 다시 열 때 지움 (plugins-remove.txt) · 아니면 바로 휴지통 · 「저장 및 재시작」 = 바로 적용 */
static int paSel = -1, paTop; static int sRestart;   /* paTop = 위로 넘긴 픽셀 */
static void plCascadeOff(void) { for (int ch = 1, g = 0; ch && g < 8; g++) { ch = 0; for (int i = 0; i < NPLG; i++) if (PLG[i].on && PLG[i].parent[0]) { int q = plFind(PLG[i].parent); if (q < 0 || !PLG[q].on) { PLG[i].on = 0; ch = 1; } } } }   /* 부모를 끄면 자식도 */
static void plRangeText(const Plug *p, wchar_t *o, int n) { if (p->range[0]) wcsncpy(o, p->range, n - 1); else wcsncpy(o, T(S_PL_ANYVER), n - 1); o[n - 1] = 0; }
static int plToggle(HWND owner, int k) {   /* 켜기 · 끄기 (다음에 열 때부터) · 1 = 바뀜 */
    if (k < 0 || k >= NPLG) return 0; Plug *p = &PLG[k]; wchar_t m[1400], r[64];
    if (!p->on && p->pendDel) { _snwprintf(m, 1400, T(S_PL_PENDING), p->title); m[1399] = 0; MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONWARNING); return 0; }
    if (!p->on && p->verBad) { plRangeText(p, r, 64); _snwprintf(m, 1400, T(S_PL_VERBAD), p->title, JDH_VER_W, r); m[1399] = 0; MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONWARNING); return 0; }
    if (!p->on) { _snwprintf(m, 1024, T(S_PL_WARN), p->title); m[1023] = 0;
        for (int q = p->parent[0] ? plFind(p->parent) : -1, g = 0; q >= 0 && g < 8; q = PLG[q].parent[0] ? plFind(PLG[q].parent) : -1, g++) if (!PLG[q].on) { wchar_t a[300]; _snwprintf(a, 300, T(S_PL_WITHPARENT), PLG[q].title); a[299] = 0; wcscat(m, L"\n\n"); wcsncat(m, a, 1399 - wcslen(m)); }
        if (MessageBoxW(owner, m, L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONWARNING) != IDOK) return 0; }
    p->on = !p->on;
    if (p->on) for (int q = p->parent[0] ? plFind(p->parent) : -1, g = 0; q >= 0 && g < 8; q = PLG[q].parent[0] ? plFind(PLG[q].parent) : -1, g++) PLG[q].on = 1;   /* 자식을 켜면 부모도 */
    else plCascadeOff();
    plSaveList(); status(L"%ls", T(S_PL_RESTART)); return 1;
}
static int plRemove(HWND owner, int k) {   /* 「제거」 · 지울 예정이면 「제거 취소」 · 1 = 바뀜 */
    if (k < 0 || k >= NPLG) return 0; Plug *p = &PLG[k]; wchar_t m[600];
    if (p->pendDel) { plPendSet(p->name, 0); p->pendDel = 0; status(T(S_PL_UNREMOVED), p->title); return 1; }
    _snwprintf(m, 600, T(S_PL_DEL_ASK), p->title); m[599] = 0;
    if (MessageBoxW(owner, m, L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONWARNING) != IDOK) return 0;
    if (p->mod) {   /* 지금 쓰는 중 (DLL 이 잠김) → 다시 열 때 */
        plPendSet(p->name, 1); p->pendDel = 1; p->on = 0; plCascadeOff(); plSaveList();
        _snwprintf(m, 600, T(S_PL_DEL_LATER), p->title); m[599] = 0; MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONINFORMATION); status(L"%ls", m); return 1;
    }
    if (!plTrash(p->dir[0] ? p->dir : p->path)) { _snwprintf(m, 600, T(S_PL_DEL_FAIL), p->title); m[599] = 0; MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONERROR); return 0; }
    p->on = 0; plCascadeOff(); plSaveList(); logLine(T(S_PL_REMOVED), p->name);
    plScan(); return 1;
}
static int paCell(HWND h) { RECT r; GetClientRect(h, &r); return r.right / 4; }
static void paScroll(HWND h, int top) {
    RECT r; GetClientRect(h, &r); int cell = paCell(h), rows = (NPLG + 3) / 4, total = rows * cell, max = total - r.bottom; if (max < 0) max = 0;
    if (top < 0) top = 0; if (top > max) top = max; paTop = top;
    SCROLLINFO si = {sizeof si, SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL, 0, total > 0 ? total - 1 : 0, (UINT)r.bottom, paTop, 0}; SetScrollInfo(h, SB_VERT, &si, TRUE);
    InvalidateRect(h, NULL, FALSE);
}
static void paIcon(HDC dc, int cx, int cy, int s, COLORREF c) {   /* 퍼즐 조각 (선 그림 · 다른 아이콘처럼 한 색) */
    HPEN pn = CreatePen(PS_SOLID, SC(2), c); HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    int h = s / 2, k = s / 6;
    MoveToEx(dc, cx - h, cy - h, NULL); LineTo(dc, cx - k, cy - h); Arc(dc, cx - k, cy - h - k, cx + k, cy - h + k, cx + k, cy - h, cx - k, cy - h);
    MoveToEx(dc, cx + k, cy - h, NULL); LineTo(dc, cx + h, cy - h); LineTo(dc, cx + h, cy - k); Arc(dc, cx + h - k, cy - k, cx + h + k, cy + k, cx + h, cy + k, cx + h, cy - k);
    MoveToEx(dc, cx + h, cy + k, NULL); LineTo(dc, cx + h, cy + h); LineTo(dc, cx - h, cy + h); LineTo(dc, cx - h, cy - h);
    SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(pn);
}
static void paRefresh(HWND d) {   /* 고른 칸의 정보 · 「제거」 단추 글 */
    if (paSel >= NPLG) paSel = NPLG - 1;
    HWND g = GetDlgItem(d, ID_D_FIRST + 40), inf = GetDlgItem(d, ID_D_FIRST + 44), rm = GetDlgItem(d, ID_D_FIRST + 41);
    if (g) InvalidateRect(g, NULL, FALSE);
    wchar_t t[600] = L"";
    if (paSel >= 0) { const Plug *p = &PLG[paSel]; wchar_t r[64], a[160]; plRangeText(p, r, 64);
        _snwprintf(t, 600, L"%ls  ·  id %ls", p->title, p->name); t[599] = 0;
        if (p->ver[0]) { _snwprintf(a, 160, L"  ·  v%ls", p->ver); a[159] = 0; wcsncat(t, a, 599 - wcslen(t)); }
        _snwprintf(a, 160, T(S_PL_SUPPORT), r); a[159] = 0; wcsncat(t, L"  ·  ", 599 - wcslen(t)); wcsncat(t, a, 599 - wcslen(t));
        if (p->parent[0]) { _snwprintf(a, 160, T(S_PL_PARENTOF), p->parent); a[159] = 0; wcsncat(t, L"  ·  ", 599 - wcslen(t)); wcsncat(t, a, 599 - wcslen(t)); } }
    if (inf) { SetWindowTextW(inf, t); SetWindowLongPtrW(inf, GWLP_USERDATA, paSel >= 0 && PLG[paSel].verBad ? 2 : 1); InvalidateRect(inf, NULL, TRUE); }
    if (rm) { SetWindowTextW(rm, T(paSel >= 0 && PLG[paSel].pendDel ? S_PL_UNREMOVE : S_PL_REMOVE)); EnableWindow(rm, paSel >= 0); InvalidateRect(rm, NULL, TRUE); }
}
static LRESULT CALLBACK PaGridProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC wdc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HDC dc = CreateCompatibleDC(wdc); HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom); HGDIOBJ ob = SelectObject(dc, bm);
        fillRect(dc, 0, 0, r.right, r.bottom, TH.bg);
        int cell = paCell(h), pad = SC(6);
        if (!NPLG) textAt(dc, hFontUI, TH.dim, SC(16), 0, r.right - SC(32), r.bottom, T(S_PL_NONE), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        for (int i = 0; i < NPLG; i++) {
            const Plug *p = &PLG[i];
            int x = (i % 4) * cell, y = (i / 4) * cell - paTop; if (y + cell < 0 || y > r.bottom) continue;
            int sel = i == paSel, off = p->verBad || p->pendDel;
            COLORREF edge = p->on ? TH.accent : sel ? TH.text : TH.line;
            roundRect(dc, x + pad, y + pad, cell - 2 * pad, cell - 2 * pad, SC(8), sel ? TH.panel2 : TH.panel, edge);
            if (p->on) roundRect(dc, x + pad + 1, y + pad + 1, cell - 2 * pad - 2, cell - 2 * pad - 2, SC(8), sel ? TH.panel2 : TH.panel, edge);   /* 켜짐 = 두꺼운 강조 테두리 */
            paIcon(dc, x + cell / 2, y + cell / 2 - SC(14), cell / 3, off ? TH.line : p->on ? TH.accent : TH.dim);
            if (p->ver[0]) { wchar_t v[40]; _snwprintf(v, 40, L"v%ls", p->ver); v[39] = 0; textAt(dc, hFontSmall, TH.dim, x + pad + SC(6), y + pad + SC(4), cell - 2 * pad - SC(12), SC(16), v, DT_RIGHT | DT_SINGLELINE | DT_END_ELLIPSIS); }
            wchar_t nm[160]; _snwprintf(nm, 160, L"%ls%ls", p->depth ? L"ㄴ " : L"", p->title); nm[159] = 0;
            textAt(dc, hFontUI, off ? TH.dim : TH.text, x + pad + SC(4), y + cell - pad - SC(46), cell - 2 * pad - SC(8), SC(20), nm, DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            int tg = p->pendDel ? S_PL_TAG_DEL : p->verBad ? S_PL_TAG_BAD : p->orphan ? S_PL_TAG_ORPHAN : p->on ? S_PL_TAG_ON : S_PL_TAG_OFF;
            textAt(dc, hFontSmall, off || p->orphan ? CR_RED : p->on ? TH.accent : TH.dim, x + pad, y + cell - pad - SC(24), cell - 2 * pad, SC(18), T(tg), DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc);
        EndPaint(h, &ps); return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: paScroll(h, paTop); return 0;
    case WM_VSCROLL: {
        RECT r; GetClientRect(h, &r); int cell = paCell(h), t = paTop; SCROLLINFO si = {sizeof si, SIF_TRACKPOS}; GetScrollInfo(h, SB_VERT, &si);
        switch (LOWORD(wp)) { case SB_LINEUP: t -= cell / 4; break; case SB_LINEDOWN: t += cell / 4; break; case SB_PAGEUP: t -= r.bottom; break; case SB_PAGEDOWN: t += r.bottom; break;
            case SB_THUMBTRACK: case SB_THUMBPOSITION: t = si.nTrackPos; break; case SB_TOP: t = 0; break; case SB_BOTTOM: t = 1 << 28; break; }
        paScroll(h, t); return 0;
    }
    case WM_MOUSEWHEEL: paScroll(h, paTop - GET_WHEEL_DELTA_WPARAM(wp) * paCell(h) / 2 / WHEEL_DELTA); return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: {   /* 왼쪽 = 고르고 켜기 · 끄기 · 오른쪽 = 고르기만 */
        SetFocus(h); int cell = paCell(h), x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp) + paTop, k = (y / cell) * 4 + x / cell;
        paSel = x / cell < 4 && k >= 0 && k < NPLG ? k : -1;
        if (paSel >= 0 && msg == WM_LBUTTONDOWN) plToggle(GetParent(h), paSel);
        paRefresh(GetParent(h)); return 0;
    }
    case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS;
    case WM_KEYDOWN: {
        if (wp == VK_SPACE) { if (paSel >= 0) { plToggle(GetParent(h), paSel); paRefresh(GetParent(h)); } return 0; }
        if (wp == VK_DELETE) { SendMessageW(GetParent(h), WM_COMMAND, ID_D_FIRST + 41, 0); return 0; }
        int k = paSel < 0 ? 0 : paSel;
        if (paSel < 0) ; else if (wp == VK_LEFT) k--; else if (wp == VK_RIGHT) k++; else if (wp == VK_UP) k -= 4; else if (wp == VK_DOWN) k += 4; else return 0;
        if (k < 0 || k >= NPLG) return 0; paSel = k;
        { RECT r; GetClientRect(h, &r); int cell = paCell(h), y = (k / 4) * cell; if (y < paTop) paScroll(h, y); else if (y + cell > paTop + r.bottom) paScroll(h, y + cell - r.bottom); }
        paRefresh(GetParent(h)); return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static int paCmd(HWND d, int id, int code) {
    (void)code;
    if (id == ID_D_FIRST + 41) { if (plRemove(d, paSel)) { HWND g = GetDlgItem(d, ID_D_FIRST + 40); if (g) paScroll(g, paTop); paRefresh(d); } return 0; }
    if (id == ID_D_FIRST + 42) { plSaveList(); cfgSave(); sRestart = 1; return 1; }   /* 저장 및 재시작 */
    return id == IDOK;
}
static HWND buildPlApply(DlgCtx *c) {
    int W = SC(520), M = SC(20), y = SC(16), gw = W - 2 * M, sb = GetSystemMetrics(SM_CXVSCROLL);
    HWND d = dlgNew(T(S_PLAPPLY), W, SC(640), c);
    y += dlgLabelFit(d, M, y, gw, SC(36), T(S_PLAPPLY_HINT), 1) + SC(4);
    plScan(); paSel = -1; paTop = 0;
    static int reg; HINSTANCE hi = GetModuleHandleW(NULL);
    if (!reg) { WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = PaGridProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_HAND); wc.lpszClassName = L"JBDevPlGrid"; RegisterClassExW(&wc); reg = 1; }
    int cell = (gw - sb) / 4, gh = cell * 4;   /* 한 화면 = 4 × 4 · 넘치면 스크롤 */
    HWND g = CreateWindowExW(0, L"JBDevPlGrid", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_BORDER, M, y, gw, gh + 2, d, (HMENU)(INT_PTR)(ID_D_FIRST + 40), hi, NULL);
    darkScroll(g); paScroll(g, 0); y += gh + 2 + SC(8);
    { HWND inf = dlgLabel(d, M, y, gw, SC(36), L"", 1); SetWindowLongPtrW(inf, GWLP_ID, ID_D_FIRST + 44); } y += SC(42);
    HWND rm = dlgButton(d, ID_D_FIRST + 41, M, y, SC(110), SC(30), T(S_PL_REMOVE), BS_J_PLAIN);
    { HDC dc = GetDC(d); int rw = textW(dc, hFontBold, T(S_PL_SAVERESTART)) + SC(28); ReleaseDC(d, dc);
      dlgButton(d, ID_D_FIRST + 42, W - M - SC(88) - SC(8) - rw, y, rw, SC(30), T(S_PL_SAVERESTART), BS_J_PRIMARY); }
    dlgButton(d, IDOK, W - M - SC(88), y, SC(88), SC(30), T(S_CLOSE), BS_J_PLAIN); y += SC(30) + SC(16);
    EnableWindow(rm, FALSE);
    dlgFit(d, y); return d;
}
static void cmdPlApply(HWND owner) {   /* 설정 · 중요 설정 창 위에 띄움 · 닫으면 그 창으로 돌아감 (저장 및 재시작 = sRestart) */
    DlgCtx c = {0, 0, paCmd}; HWND d = buildPlApply(&c);
    EnableWindow(owner, FALSE); ShowWindow(d, SW_SHOW); SetFocus(GetDlgItem(d, ID_D_FIRST + 40));
    MSG m;
    while (!c.done && GetMessageW(&m, NULL, 0, 0)) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) break;
        if (!IsDialogMessageW(d, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    EnableWindow(owner, TRUE); DestroyWindow(d); SetForegroundWindow(owner);
}
/* ================= ☰ → 설정 (웹 판과 같은 항목: 언어 · 램 한도 · UI) ================= */
static void applyLang(void); static void applyTheme(void);
static int sTab; static HWND sTabB[5];
static HWND sDsync[5], sAuto[5], sAmbName, sAmbPlay, sAmbVol, sProjVol, sAmbVolL, sProjVolL;   /* 자동 저장 · 사운드 탭 */
static const int AUTOSAVE_OPT[5] = {0, 1, 2, 5, 10}; static const int DIRSYNC_OPT[5] = {0, 1, 3, 10, 30};
static HWND sLang, sTheme[3], sRamSeg[2], sRamSl, sRamVal, sSepCon, sMajor, sExp; static int sReopen, sRamTyping, sRestart;
/* 슬라이더 (직접 그림): 값 = 1 ~ 64 (× 128 MB) · 끌거나 ← → 로 · 바뀌면 부모에 WM_COMMAND (코드 1) */
static int slVal(HWND h) { return (int)GetWindowLongPtrW(h, GWLP_USERDATA); }
static int slMin(HWND h) { HANDLE v = GetPropW(h, L"slmin1"); return v ? (int)(INT_PTR)v - 1 : 1; }   /* 범위 (기본 1 ~ 64 · 볼륨 0 ~ 100) */
static int slMax(HWND h) { HANDLE v = GetPropW(h, L"slmax"); return v ? (int)(INT_PTR)v : 64; }
static void slSet(HWND h, int v, int notify) {
    if (v < slMin(h)) v = slMin(h); if (v > slMax(h)) v = slMax(h); if (v == slVal(h)) return;
    SetWindowLongPtrW(h, GWLP_USERDATA, v); InvalidateRect(h, NULL, FALSE);
    if (notify) SendMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), 1), (LPARAM)h);
}
static LRESULT CALLBACK SliderProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    RECT r; GetClientRect(h, &r); int pad = SC(8), W = r.right - 2 * pad;
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC wdc = BeginPaint(h, &ps);
        HDC dc = CreateCompatibleDC(wdc); HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom); HGDIOBJ ob = SelectObject(dc, bm);
        int on = IsWindowEnabled(h), v = slVal(h), cy = r.bottom / 2, lo = slMin(h), span = slMax(h) - lo > 0 ? slMax(h) - lo : 1, x = pad + (int)((long long)W * (v - lo) / span);
        fillRect(dc, 0, 0, r.right, r.bottom, TH.panel);
        roundRect(dc, pad, cy - SC(2), W, SC(4), SC(4), TH.panel2, TH.panel2);
        if (on) roundRect(dc, pad, cy - SC(2), x - pad, SC(4), SC(4), TH.accent, TH.accent);
        roundRect(dc, x - SC(7), cy - SC(7), SC(14), SC(14), SC(14), on ? TH.text : TH.panel2, on ? TH.text : mix(TH.panel, TH.text, 80));
        if (GetFocus() == h) { RECT f = {1, 1, r.right - 1, r.bottom - 1}; DrawFocusRect(dc, &f); }
        BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc);
        EndPaint(h, &ps); return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: SetFocus(h); SetCapture(h); /* 이어서 */
    case WM_MOUSEMOVE: if (msg == WM_MOUSEMOVE && GetCapture() != h) return 0;
        { int x = GET_X_LPARAM(lp) - pad, lo = slMin(h), span = slMax(h) - lo; slSet(h, lo + (int)(((long long)x * span + W / 2) / (W > 0 ? W : 1)), 1); } return 0;
    case WM_LBUTTONUP: if (GetCapture() == h) ReleaseCapture(); return 0;
    case WM_GETDLGCODE: return DLGC_WANTARROWS;
    case WM_KEYDOWN:
        if (wp == VK_LEFT || wp == VK_DOWN) slSet(h, slVal(h) - 1, 1); else if (wp == VK_RIGHT || wp == VK_UP) slSet(h, slVal(h) + 1, 1);
        else if (wp == VK_HOME) slSet(h, slMin(h), 1); else if (wp == VK_END) slSet(h, slMax(h), 1); return 0;
    case WM_SETFOCUS: case WM_KILLFOCUS: case WM_ENABLE: InvalidateRect(h, NULL, FALSE); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static void ramShow(void) {   /* 램 한도 칸: 자동이면 슬라이더 · 숫자 칸을 끔 */
    int custom = CFG.ram != 0, mb = custom ? CFG.ram : slVal(sRamSl) * 128;
    SetWindowLongPtrW(sRamSeg[0], GWLP_USERDATA, custom ? BS_J_SEGOFF : BS_J_SEGON); SetWindowLongPtrW(sRamSeg[1], GWLP_USERDATA, custom ? BS_J_SEGON : BS_J_SEGOFF);
    EnableWindow(sRamSl, custom); EnableWindow(sRamVal, custom);
    if (!sRamTyping) { wchar_t t[16]; _snwprintf(t, 16, L"%d", mb); t[15] = 0; sRamTyping = 1; SetWindowTextW(sRamVal, t); sRamTyping = 0; }
    InvalidateRect(sRamSeg[0], NULL, FALSE); InvalidateRect(sRamSeg[1], NULL, FALSE);
}
/* 숫자 칸: 치는 동안 128 ~ 8192 안이면 바로 반영 (슬라이더도 옮김) · 칸을 떠나거나 닫을 때 범위로 맞춤 */
static void ramTyped(int final) {
    if (!CFG.ram) return;
    wchar_t t[16]; GetWindowTextW(sRamVal, t, 16); int v = _wtoi(t);
    if (final) { if (v < 128) v = 128; if (v > 8192) v = 8192; }
    else if (v < 128 || v > 8192) return;
    CFG.ram = v; cfgSave(); slSet(sRamSl, (v + 64) / 128, 0);
    if (final) ramShow();
}
/* 설정 탭: 표시 · 기능 · 패치 노트 — 칸마다 "jbtab" 속성 (1 + 탭 번호 · 0 = 늘 보임) */
static void tabMark(HWND d, int t) { for (HWND k = GetWindow(d, GW_CHILD); k; k = GetWindow(k, GW_HWNDNEXT)) if (!GetPropW(k, L"jbtab")) SetPropW(k, L"jbtab", (HANDLE)(INT_PTR)(t + 1)); }
static void setTab(HWND d, int t) {
    sTab = t;
    for (HWND k = GetWindow(d, GW_CHILD); k; k = GetWindow(k, GW_HWNDNEXT)) { int m = (int)(INT_PTR)GetPropW(k, L"jbtab"); if (m > 0 && m < 9) ShowWindow(k, m == t + 1 ? SW_SHOWNA : SW_HIDE); }
    static const int TABPOS[5] = {0, 1, 3, 4, 2};   /* 탭 번호 → 단추 자리 (사운드 = 셋째 단추) */
    for (int i = 0; i < 5; i++) if (sTabB[i]) { SetWindowLongPtrW(sTabB[i], GWLP_USERDATA, i == TABPOS[t < 0 || t > 4 ? 0 : t] ? BS_J_SEGON : BS_J_SEGOFF); InvalidateRect(sTabB[i], NULL, FALSE); }
}
/* 버그 제보 탭: 환경 정보 (판 · Windows · 언어 · 테마 · 배율 · 플러그인) — 경로 · 프로젝트 이름은 넣지 않음 */
static void bugInfo(wchar_t *o, int n) {
    DWORD ma = 0, mi = 0, bu = 0; { typedef LONG (WINAPI *RGV)(OSVERSIONINFOW *); HMODULE nt = GetModuleHandleW(L"ntdll.dll"); RGV f = nt ? (RGV)(void *)GetProcAddress(nt, "RtlGetVersion") : NULL;
      OSVERSIONINFOW vi; ZeroMemory(&vi, sizeof vi); vi.dwOSVersionInfoSize = sizeof vi; if (f && !f(&vi)) { ma = vi.dwMajorVersion; mi = vi.dwMinorVersion; bu = vi.dwBuildNumber; } }
    static const wchar_t *tn[3] = {L"default", L"dark", L"light"}; int th = themeNow();
    wchar_t pl[600] = L""; for (int i = 0; i < NPLG; i++) if (PLG[i].on) { if (pl[0]) wcsncat(pl, L", ", 599 - wcslen(pl)); wcsncat(pl, PLG[i].name, 599 - wcslen(pl)); if (!PLG[i].mod) wcsncat(pl, L" (not loaded)", 599 - wcslen(pl)); }
    _snwprintf(o, n, L"JawBreaker Dev. %ls (JDH %ls · engine 1.9.3)\r\nWindows %lu.%lu.%lu (%ls)\r\nUI: %ls · theme %ls · scale %d%%\r\nplugins: %ls%ls",
        JDH_VER_W, JDH_VER_W, ma, mi, bu, sizeof(void *) == 8 ? L"x64" : L"x86", LANGCODE[LANG], th < 3 ? tn[th] : PTSEL, DPI * 100 / 96, pl[0] ? pl : L"-", SAFE ? L" · safe mode" : L"");
    o[n - 1] = 0;
}
static void bugCopy(HWND d) {
    wchar_t t[1200]; bugInfo(t, 1200); size_t b = (wcslen(t) + 1) * sizeof(wchar_t);
    if (!OpenClipboard(d)) return; EmptyClipboard();
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, b); if (g) { memcpy(GlobalLock(g), t, b); GlobalUnlock(g); if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g); }
    CloseClipboard(); status(L"%ls", T(S_BUG_COPIED));
}
static void bugOpen(void) {   /* 새 이슈 창: 본문 = 적을 칸 + 환경 정보 (UTF-8 퍼센트 인코딩) */
    wchar_t t[1200], body[1600]; bugInfo(t, 1200);
    _snwprintf(body, 1600, L"### 무엇을 했나요 / What I did\n\n\n### 기대한 것 / Expected\n\n\n### 실제로 일어난 것 / What happened\n\n\n### 환경 / Environment\n```\n%ls\n```\n", t); body[1599] = 0;
    for (wchar_t *q = body; *q; q++) if (*q == L'\r') *q = L' ';
    char u8[6000]; WideCharToMultiByte(CP_UTF8, 0, body, -1, u8, sizeof u8, NULL, NULL); u8[sizeof u8 - 1] = 0;
    static char url[20000]; int k = snprintf(url, sizeof url, "https://github.com/yeongdukdaegae/jbh/issues/new?body=");
    for (unsigned char *c = (unsigned char *)u8; *c && k < (int)sizeof url - 4; c++) { if (isalnum(*c) || strchr("-_.~", *c)) url[k++] = (char)*c; else k += snprintf(url + k, 4, "%%%02X", *c); }
    url[k] = 0; ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
}
static HWND sFont;
static void codeFontApply(int face);
static void fontComboFill(void) {   /* 기본 고정폭 글꼴 + 가져온 글꼴 (fonts 폴더) + 지금 글꼴 */
    if (!sFont) return; SendMessageW(sFont, CB_RESETCONTENT, 0, 0);
    const wchar_t *base[] = { L"Consolas", L"Cascadia Mono", L"Courier New", L"Lucida Console" };
    for (int i = 0; i < 4; i++) SendMessageW(sFont, CB_ADDSTRING, 0, (LPARAM)base[i]);
    wchar_t d[MAX_PATH], q[MAX_PATH]; if (appPath(L"fonts", d)) { _snwprintf(q, MAX_PATH, L"%ls\\*", d); q[MAX_PATH - 1] = 0; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(q, &fd);
        if (h != INVALID_HANDLE_VALUE) { do { wchar_t p[MAX_PATH], fam[LF_FACESIZE]; _snwprintf(p, MAX_PATH, L"%ls\\%ls", d, fd.cFileName); p[MAX_PATH - 1] = 0;
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fontFamily(p, fam) && SendMessageW(sFont, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)fam) == CB_ERR) SendMessageW(sFont, CB_ADDSTRING, 0, (LPARAM)fam); } while (FindNextFileW(h, &fd)); FindClose(h); } }
    LRESULT k = SendMessageW(sFont, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)CODEFACE); if (k == CB_ERR) k = SendMessageW(sFont, CB_ADDSTRING, 0, (LPARAM)CODEFACE);
    SendMessageW(sFont, CB_SETCURSEL, k, 0);
}
static void fontUse(const wchar_t *fam) { codeFaceSet(fam); cfgSave(); codeFontApply(1); recolor(); status(T(S_FONT_SET), CODEFACE); }
static int fontImport(HWND d) {   /* 글꼴 파일 고르기 → fonts 폴더로 복사 → 이 프로세스에 등록 → 편집기에 적용 */
    wchar_t f[MAX_PATH]; OPENFILENAMEW o; ZeroMemory(&o, sizeof o); f[0] = 0; o.lStructSize = sizeof o; o.hwndOwner = d; o.lpstrFile = f; o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"Font (*.ttf; *.otf; *.ttc)\0*.ttf;*.otf;*.ttc\0\0"; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR; if (!GetOpenFileNameW(&o)) return 0;
    wchar_t fam[LF_FACESIZE]; if (!fontFamily(f, fam)) { MessageBoxW(d, T(S_FONT_BAD), L"JawBreaker Dev.", MB_ICONWARNING); return 0; }
    wchar_t dir[MAX_PATH], dst[MAX_PATH]; if (!appPath(L"fonts", dir)) return 0; CreateDirectoryW(dir, NULL);
    const wchar_t *nm = wcsrchr(f, L'\\'); nm = nm ? nm + 1 : f; _snwprintf(dst, MAX_PATH, L"%ls\\%ls", dir, nm); dst[MAX_PATH - 1] = 0;
    if (_wcsicmp(f, dst)) CopyFileW(f, dst, FALSE);
    AddFontResourceExW(dst, FR_PRIVATE, 0); fontUse(fam); fontComboFill(); return 0;
}
static int setCmd(HWND d, int id, int code) {
    if (id == ID_D_FIRST + 160 && code == CBN_SELCHANGE) { int k = (int)SendMessageW(sFont, CB_GETCURSEL, 0, 0); wchar_t fam[LF_FACESIZE];
        if (k >= 0 && SendMessageW(sFont, CB_GETLBTEXTLEN, k, 0) < LF_FACESIZE) { SendMessageW(sFont, CB_GETLBTEXT, k, (LPARAM)fam); if (wcscmp(fam, CODEFACE)) fontUse(fam); } return 0; }
    if (id == ID_D_FIRST + 161) return fontImport(d);
    if (id == ID_D_FIRST && code == CBN_SELCHANGE) { int k = (int)SendMessageW(sLang, CB_GETCURSEL, 0, 0); if (k >= 0 && k < 5 && k != LANG) { CFG.lang = k; cfgSave(); applyLang(); sReopen = 1; return 1; } return 0; }
    if (id >= ID_D_FIRST + 2 && id <= ID_D_FIRST + 4) {   /* 테마 */
        int t = id - ID_D_FIRST - 2; if (t == themeNow()) return 0;
        CFG.mono = t; PTSEL[0] = 0; cfgSave(); applyTheme(); sReopen = 1; return 1;   /* 창도 새 색으로 다시 엶 */
    }
    if (id >= ID_D_FIRST + 80 && id < ID_D_FIRST + 80 + NPOPT) {   /* 플러그인 표시 설정 */
        PlOpt *o = &POPT[id - ID_D_FIRST - 80]; o->val = !o->val; cfgSave();
        HWND b = GetDlgItem(d, id); if (b) { SetWindowLongPtrW(b, GWLP_USERDATA, o->val ? BS_J_CHKON : BS_J_CHKOFF); InvalidateRect(b, NULL, FALSE); }
        plFire(JDH_EV_OPTION, o->key); return 0;
    }
    if (id >= ID_D_FIRST + 60 && id < ID_D_FIRST + 60 + NPTH) {   /* 플러그인 테마 (API 2 theme) */
        int k = id - ID_D_FIRST - 60; if (themeNow() == 3 + k) return 0;
        wcscpy(PTSEL, PTH[k].name); cfgSave(); applyTheme(); sReopen = 1; return 1;
    }
    if (id == ID_D_FIRST + 5 || id == ID_D_FIRST + 6) { CFG.ram = id == ID_D_FIRST + 5 ? 0 : slVal(sRamSl) * 128; cfgSave(); ramShow(); return 0; }
    if (id == ID_D_FIRST + 7 && code == 1) { CFG.ram = slVal(sRamSl) * 128; cfgSave(); ramShow(); return 0; }
    if (id == ID_D_FIRST + 8 && !sRamTyping) { if (code == EN_CHANGE) { sRamTyping = 1; ramTyped(0); sRamTyping = 0; } else if (code == EN_KILLFOCUS) ramTyped(1); return 0; }
    if (id == ID_D_FIRST + 45) { UPD_MAJOR = !UPD_MAJOR; cfgSave(); SetWindowLongPtrW(sMajor, GWLP_USERDATA, UPD_MAJOR ? BS_J_CHKON : BS_J_CHKOFF); InvalidateRect(sMajor, NULL, FALSE); return 0; }
    if (id == ID_D_FIRST + 9) { CFG.sepCon = !CFG.sepCon; cfgSave(); SetWindowLongPtrW(sSepCon, GWLP_USERDATA, CFG.sepCon ? BS_J_CHKON : BS_J_CHKOFF); InvalidateRect(sSepCon, NULL, FALSE); return 0; }
    if (id == ID_D_FIRST + 30) { wchar_t dir[MAX_PATH]; plDir(dir); if (dir[0]) { wchar_t up[MAX_PATH]; wcscpy(up, dir); wchar_t *sl = wcsrchr(up, L'\\'); if (sl) { *sl = 0; CreateDirectoryW(up, NULL); } CreateDirectoryW(dir, NULL); ShellExecuteW(NULL, L"explore", dir, NULL, NULL, SW_SHOWNORMAL); } return 0; }
    if (id == ID_D_FIRST + 31) { if (cmdRepair()) { sRestart = 1; return 1; } return 0; }
    if (id == ID_D_FIRST + 46) { EXP_SET = !EXP_SET; SetWindowLongPtrW(sExp, GWLP_USERDATA, EXP_SET ? BS_J_CHKON : BS_J_CHKOFF); InvalidateRect(sExp, NULL, FALSE); return 0; }   /* 시범적 기능 (저장 및 재시작에서 기억) */
    if (id == ID_D_FIRST + 39) { plSaveList(); cfgSave(); sRestart = 1; return 1; }   /* 저장 및 재시작 (파일은 askSaveAll · 안전 모드도 풀림) */
    if (id == ID_D_FIRST + 32) { cmdPlApply(d); return sRestart; }   /* 적용 창의 「저장 및 재시작」 */
    if (id >= ID_D_FIRST + 120 && id < ID_D_FIRST + 120 + NPLSET) { PlSet *ps = &PLSET[id - ID_D_FIRST - 120]; if (ps->fn) ps->fn(ps->ud); return 0; }   /* 플러그인 설정 단추 (host->setting) */
    if (id == ID_D_FIRST + 37) { cmdImportant(d); return sRestart; }
    if (SAFE && id == ID_D_FIRST + 36) {   /* 안전 모드: 전부 초기화 */
        if (MessageBoxW(d, T(S_PL_RESET_ASK), L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONWARNING) != IDOK) return 0;
        wchar_t dir[MAX_PATH], lp[MAX_PATH]; plDir(dir); plListPath(lp);
        if (dir[0]) plTrash(dir); if (lp[0]) DeleteFileW(lp);
        sReopen = 1; return 1;
    }
    if (id >= ID_D_FIRST + 170 && id <= ID_D_FIRST + 174) {   /* 폴더 새로고침 간격 */
        DIRSYNC = DIRSYNC_OPT[id - ID_D_FIRST - 170]; cfgSave(); dirsyncArm();
        for (int i = 0; i < 5; i++) if (sDsync[i]) { SetWindowLongPtrW(sDsync[i], GWLP_USERDATA, DIRSYNC == DIRSYNC_OPT[i] ? BS_J_SEGON : BS_J_SEGOFF); InvalidateRect(sDsync[i], NULL, FALSE); }
        return 0;
    }
    if (id >= ID_D_FIRST + 140 && id <= ID_D_FIRST + 144) {   /* 자동 저장 간격 */
        AUTOSAVE = AUTOSAVE_OPT[id - ID_D_FIRST - 140]; cfgSave(); autosaveArm();
        for (int i = 0; i < 5; i++) if (sAuto[i]) { SetWindowLongPtrW(sAuto[i], GWLP_USERDATA, AUTOSAVE == AUTOSAVE_OPT[i] ? BS_J_SEGON : BS_J_SEGOFF); InvalidateRect(sAuto[i], NULL, FALSE); }
        return 0;
    }
    if (id == ID_D_FIRST + 150) {   /* 앰비언트 파일 고르기 → 바로 틂 */
        wchar_t f[MAX_PATH] = L""; OPENFILENAMEW of; ZeroMemory(&of, sizeof of); of.lStructSize = sizeof of; of.hwndOwner = d;
        of.lpstrFilter = L"mp3 · wav · wma · m4a\0*.mp3;*.wav;*.wma;*.m4a;*.aac\0*.*\0*.*\0"; of.lpstrFile = f; of.nMaxFile = MAX_PATH; of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&of)) return 0;
        wcsncpy(AMBPATH, f, MAX_PATH - 1); AMBPATH[MAX_PATH - 1] = 0; AMBON = ambPlay(); if (!AMBON) msgf(MB_ICONWARNING, T(S_AMB_FAIL), f);
        cfgSave(); sReopen = 1; return 1;
    }
    if (id == ID_D_FIRST + 151) { if (AMBPLAYING || AMBPAUSED) { ambClose(); AMBON = 0; } else { AMBON = ambPlay(); if (!AMBON && AMBPATH[0]) msgf(MB_ICONWARNING, T(S_AMB_FAIL), AMBPATH); } cfgSave(); sReopen = 1; return 1; }
    if (id == ID_D_FIRST + 152) { ambClose(); AMBON = 0; AMBPATH[0] = 0; cfgSave(); sReopen = 1; return 1; }
    if ((id == ID_D_FIRST + 153 || id == ID_D_FIRST + 154) && code == 1) {   /* 볼륨 (끄는 동안 바로) */
        int k = id - ID_D_FIRST - 153, v = slVal(k ? sProjVol : sAmbVol); wchar_t t[16]; _snwprintf(t, 16, L"%d%%", v); t[15] = 0; SetWindowTextW(k ? sProjVolL : sAmbVolL, t);
        if (k) { PROJVOL = v; projVolEnv(); } else { AMBVOL = v; ambVolApply(); }
        cfgSave(); return 0;
    }
    if (id == ID_D_FIRST + 47) { setTab(d, 4); return 0; }   /* 사운드 탭 */
    if (id >= ID_D_FIRST + 33 && id <= ID_D_FIRST + 35) { setTab(d, id - ID_D_FIRST - 33); return 0; }
    if (id == ID_D_FIRST + 41) { setTab(d, 3); return 0; }   /* 버그 제보 탭 */
    if (id == ID_D_FIRST + 42) { bugOpen(); return 0; }
    if (id == ID_D_FIRST + 43) { bugCopy(d); return 0; }
    if (id == IDOK) ramTyped(1);
    return id == IDOK;
}
/* .jbp 설치 (중요 설정의 단추 · 창에 끌어다 놓기): 확인 → 정보 + 긴 경고 창 → plugins\<id>\ 에 풂 · 1 = 설치함 */
static int dlgRunOver(HWND owner, HWND d, DlgCtx *c) {   /* 다른 창 위에 띄우는 dlgRun */
    EnableWindow(owner, FALSE); ShowWindow(d, SW_SHOW);
    MSG m;
    while (!c->done && GetMessageW(&m, NULL, 0, 0)) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { c->result = IDCANCEL; break; }
        if (!IsDialogMessageW(d, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    EnableWindow(owner, TRUE); DestroyWindow(d); SetForegroundWindow(owner); return c->result;
}
static int jbpDlgCmd(HWND d, int id, int code) { (void)d; (void)code; return id == IDOK || id == IDCANCEL; }
static HWND buildJbpInstall(DlgCtx *c, const JbpInfo *in) {
    int W = SC(560), M = SC(20), y = SC(18), fw = W - 2 * M; wchar_t t[1200], a[600];
    HWND d = dlgNew(T(S_JBP_TITLE), W, SC(500), c);
    MultiByteToWideChar(CP_UTF8, 0, in->name, -1, a, 300); _snwprintf(t, 1200, L"%ls   %hs", a, in->version); t[1199] = 0;
    { HWND h = dlgLabel(d, M, y, fw, SC(24), t, 0); SendMessageW(h, WM_SETFONT, (WPARAM)hFontBold, TRUE); } y += SC(28);
    { wchar_t au[200] = L""; MultiByteToWideChar(CP_UTF8, 0, in->author, -1, au, 200); _snwprintf(t, 1200, L"id %hs%ls%ls%ls", in->id, au[0] ? L"  ·  " : L"", au[0] ? T(S_JBP_BY) : L"", au[0] ? L" " : L""); t[1199] = 0; wcsncat(t, au, 1199 - wcslen(t)); dlgLabel(d, M, y, fw, SC(20), t, 1); y += SC(24); }
    if (in->desc[0]) { MultiByteToWideChar(CP_UTF8, 0, in->desc, -1, a, 600); a[599] = 0; dlgLabel(d, M, y, fw, SC(40), a, 0); y += SC(46); }
    if (jbpVerFit(in, JDH_VERSION)) { wchar_t r[64]; _snwprintf(r, 64, L"%hs ~ %hs", in->jdhMin, in->jdhMax); r[63] = 0; _snwprintf(t, 1200, T(S_JBP_VERBAD), JDH_VER_W, r); t[1199] = 0; dlgLabel(d, M, y, fw, SC(40), t, 2); y += SC(44); }   /* 지원 Dev. 판 밖 */
    y += SC(6); dlgLabel(d, M, y, fw, SC(22), T(S_JBP_WARN_H), 2); y += SC(28);
    dlgLabel(d, M, y, fw, SC(190), T(S_JBP_WARN), 0); y += SC(196);
    dlgButton(d, IDCANCEL, W - M - SC(170) - SC(8) - SC(88), y, SC(88), SC(30), T(S_CANCELB), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(170), y, SC(170), SC(30), T(S_JBP_GO), BS_J_PRIMARY); y += SC(30) + SC(16);
    dlgFit(d, y); return d;
}
typedef struct { wchar_t dir[MAX_PATH]; } JbpDst;
static int jbpPutWin(void *ud, const char *rel, const uint8_t *data, size_t len) {
    JbpDst *ds = ud; wchar_t r[MAX_PATH], p[MAX_PATH]; MultiByteToWideChar(CP_UTF8, 0, rel, -1, r, MAX_PATH); r[MAX_PATH - 1] = 0;
    _snwprintf(p, MAX_PATH, L"%ls\\%ls", ds->dir, r); p[MAX_PATH - 1] = 0;
    for (wchar_t *q = p + wcslen(ds->dir) + 1; *q; q++) if (*q == L'/') { *q = 0; CreateDirectoryW(p, NULL); *q = L'\\'; }   /* 중간 폴더 */
    if (!data) { CreateDirectoryW(p, NULL); return 0; }
    return !writeFileA(p, (const char *)data, (DWORD)len);
}
static void plDelTree(const wchar_t *dir);
static int plInstallJbp(HWND owner, const wchar_t *file) {
    DWORD n = 0; char *z = readFileA(file, &n); char err[400]; wchar_t m[800];
    JbpInfo in;
    if (!z || jbpCheck((const uint8_t *)z, n, &in, JDH_PLUGIN_API, err, sizeof err)) {
        if (!z) snprintf(err, sizeof err, "%s", "-"); wchar_t we[400]; MultiByteToWideChar(CP_UTF8, 0, err, -1, we, 400); we[399] = 0;
        _snwprintf(m, 800, T(S_JBP_BAD), we); m[799] = 0; MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONERROR); free(z); return 0;
    }
    wchar_t wid[64]; MultiByteToWideChar(CP_UTF8, 0, in.id, -1, wid, 64); wid[63] = 0;
    plScan(); for (int i = 0; i < NPLG; i++) if (PLG[i].pendDel && !PLG[i].mod && !_wcsicmp(PLG[i].name, wid)) plPendSet(wid, 0);   /* 지울 예정이던 것을 다시 설치 = 지우지 않음 */ int busy = 0; wchar_t btitle[128] = L""; for (int i = 0; i < NPLG; i++) if (PLG[i].mod && !_wcsicmp(PLG[i].name, wid)) { busy = 1; wcsncpy(btitle, PLG[i].title, 127); }   /* 불러온 것 = DLL 이 잠겨 있음 → _new 에 받아 두고 다시 열 때 바꿈 */
    DlgCtx c = {0, 0, jbpDlgCmd}; if (dlgRunOver(owner, buildJbpInstall(&c, &in), &c) != IDOK) { free(z); return 0; }
    JbpDst ds; wchar_t pd[MAX_PATH]; plDir(pd); if (!pd[0]) { free(z); return 0; }
    { wchar_t up[MAX_PATH]; wcscpy(up, pd); wchar_t *sl = wcsrchr(up, L'\\'); if (sl) { *sl = 0; CreateDirectoryW(up, NULL); } CreateDirectoryW(pd, NULL); }
    if (busy) { wchar_t nd[MAX_PATH]; _snwprintf(nd, MAX_PATH, L"%ls\\_new", pd); nd[MAX_PATH - 1] = 0; CreateDirectoryW(nd, NULL); _snwprintf(ds.dir, MAX_PATH, L"%ls\\_new\\%ls", pd, wid); }
    else _snwprintf(ds.dir, MAX_PATH, L"%ls\\%ls", pd, wid);
    ds.dir[MAX_PATH - 1] = 0;
    if (GetFileAttributesW(ds.dir) != INVALID_FILE_ATTRIBUTES) { plDelTree(ds.dir); RemoveDirectoryW(ds.dir); }   /* 같은 id = 새 판으로 */
    CreateDirectoryW(ds.dir, NULL);
    if (jbpExtract((const uint8_t *)z, n, jbpPutWin, &ds, err, sizeof err)) { wchar_t we[400]; MultiByteToWideChar(CP_UTF8, 0, err, -1, we, 400); we[399] = 0; _snwprintf(m, 800, T(S_JBP_BAD), we); m[799] = 0; MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONERROR); free(z); return 0; }
    free(z); wchar_t wn[128]; MultiByteToWideChar(CP_UTF8, 0, in.name, -1, wn, 128); wn[127] = 0;
    if (busy) { _snwprintf(m, 800, T(S_JBP_BUSY), btitle[0] ? btitle : wn); m[799] = 0; status(L"%ls", m); return MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONQUESTION | MB_YESNO) == IDYES ? 2 : 1; }   /* 2 = 지금 다시 엶 */
    _snwprintf(m, 800, T(S_JBP_DONE), wn); m[799] = 0; MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONINFORMATION); status(L"%ls", m); return 1;
}
static int jbpPick(HWND owner, wchar_t *f) {   /* .jbp 파일 고르기 */
    OPENFILENAMEW o; ZeroMemory(&o, sizeof o); f[0] = 0; o.lStructSize = sizeof o; o.hwndOwner = owner; o.lpstrFile = f; o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"JawBreaker plugin (*.jbp)\0*.jbp\0\0"; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR; return GetOpenFileNameW(&o);
}
/* 중요 설정 (설정 → 기능 → 「중요 설정」 단추): 플러그인 켜기 · 끄기 · 적용 · 폴더 · 복구 설치 · 안전 모드면 지우기 · 전부 초기화 */
static int impReopen;
static int impCmd(HWND d, int id, int code) {
    if (id == IDOK) return 1;
    if (id == ID_D_FIRST + 38) { wchar_t f[MAX_PATH]; int r = jbpPick(d, f) ? plInstallJbp(d, f) : 0; if (r == 2) { plSaveList(); cfgSave(); sRestart = 1; return 1; } if (r) { impReopen = 1; return 1; } return 0; }
    sReopen = 0; int r = setCmd(d, id, code);
    if (r && sReopen) { impReopen = 1; sReopen = 0; return 1; }   /* 지우기 · 초기화 뒤: 목록을 다시 그림 */
    return r && sRestart;
}
static HWND buildImportant(DlgCtx *c) {
    int W = SC(520), M = SC(20), LW = SC(110), y = SC(20), fw = W - 2 * M - LW;
    HWND d = dlgNew(T(S_IMPORTANT), W, SC(400), c);
    plScan();
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_PL), 0);   /* 0.9.5a: 켜기 · 끄기 · 제거는 「플러그인 적용」 창으로 옮김 */
    { int on = 0; for (int i = 0; i < NPLG; i++) on += PLG[i].on; wchar_t t[160]; if (NPLG) _snwprintf(t, 160, T(S_PL_COUNT), NPLG, on); else wcsncpy(t, T(S_PL_NONE), 159); t[159] = 0;
      y += dlgLabelFit(d, M + LW, y + SC(6), fw, SC(20), t, 1) + SC(12);
      wchar_t ga[96]; _snwprintf(ga, 96, L"%ls  ›", T(S_PLAPPLY)); ga[95] = 0; dlgButton(d, ID_D_FIRST + 32, M + LW, y, SC(200), SC(30), ga, BS_J_PRIMARY); y += SC(38); }
    dlgButton(d, ID_D_FIRST + 38, M + LW, y + SC(4), SC(200), SC(30), T(S_JBP_INSTALL), BS_J_PLAIN); y += SC(46);
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_EXP), 0);   /* 시범적 기능 — 하나로 모두 (작은 판 = 0.9.5a 같은 끝 글자 판의 새 기능 · 사용자) */
    sExp = dlgButton(d, ID_D_FIRST + 46, M + LW, y, fw, SC(28), T(S_EXP_ON), EXP_SET ? BS_J_CHKON : BS_J_CHKOFF); y += SC(32);
    y += dlgLabelFit(d, M + LW, y, fw, SC(20), T(S_EXP_NOTE), 1) + SC(8);
    dlgButton(d, ID_D_FIRST + 30, M + LW, y, SC(150), SC(30), T(S_PL_DIR), BS_J_PLAIN);
    dlgButton(d, ID_D_FIRST + 31, M + LW + SC(158), y, SC(150), SC(30), T(S_REPAIR), BS_J_PLAIN); y += SC(30) + SC(8);
    if (SAFE) { dlgButton(d, ID_D_FIRST + 36, M + LW, y, SC(150), SC(30), T(S_PL_RESET), BS_J_PLAIN); y += SC(30) + SC(8); }
    y += dlgLabelFit(d, M, y + SC(4), W - 2 * M, SC(20), T(S_PL_RESTARTED), 1) + SC(12);
    { HDC dc = GetDC(d); int rw = textW(dc, hFontBold, T(S_PL_SAVERESTART)) + SC(28); ReleaseDC(d, dc);   /* 플러그인은 다시 열어야 적용됨 */
      dlgButton(d, ID_D_FIRST + 39, W - M - SC(88) - SC(8) - rw, y, rw, SC(30), T(S_PL_SAVERESTART), BS_J_PRIMARY); }
    dlgButton(d, IDOK, W - M - SC(88), y, SC(88), SC(30), T(S_CLOSE), BS_J_PLAIN); y += SC(30) + SC(16);
    dlgFit(d, y); return d;
}
static void cmdImportant(HWND owner) {   /* 설정 창 위에 띄움 */
    do {
        impReopen = 0; DlgCtx c = {0, 0, impCmd}; HWND d = buildImportant(&c);
        EnableWindow(owner, FALSE); ShowWindow(d, SW_SHOW);
        MSG m;
        while (!c.done && GetMessageW(&m, NULL, 0, 0)) {
            if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) break;
            if (!IsDialogMessageW(d, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
        }
        EnableWindow(owner, TRUE); DestroyWindow(d); SetForegroundWindow(owner);
    } while (impReopen && !sRestart);
    if (!sRestart) EXP_SET = EXP_ON;   /* 저장 및 재시작을 누르지 않고 닫으면 고른 것을 버림 */
}
static HWND buildSettings(DlgCtx *c) {   /* IntelliJ 식: 이름은 왼쪽 · 칸은 오른쪽 · 단추는 오른쪽 아래 */
    int W = SC(760), M = SC(24), LW = SC(140), y = SC(20), fw = W - 2 * M - LW;   /* 0.9.3: 520 → 760 (사용자 요청 · 창 키움) */
    HWND d = dlgNew(T(S_SET_TITLE), W, SC(680), c);
    {   /* 탭: 표시 · 기능 · 패치 노트 · 버그 제보 */
        const int tn[5] = {S_TAB_VIEW, S_TAB_FUNC, S_TAB_SOUND, S_PATCH, S_TAB_BUG}, ti[5] = {33, 34, 47, 35, 41}; int bw = SC(124);   /* 사운드 탭 = 셋째 · sTab 번호: 0 표시 · 1 기능 · 2 패치 노트 · 3 버그 · 4 사운드 */
        for (int i = 0; i < 5; i++) { sTabB[i] = dlgButton(d, ID_D_FIRST + ti[i], M + i * (bw + SC(4)), y, bw, SC(30), T(tn[i]), BS_J_SEGOFF); SetPropW(sTabB[i], L"jbtab", (HANDLE)(INT_PTR)9); }
        y += SC(30) + SC(22);
    }
    int y0 = y, yEnd;
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_LANG), 0);
    sLang = dlgCombo(d, ID_D_FIRST, M + LW, y, fw); for (int i = 0; i < 5; i++) SendMessageW(sLang, CB_ADDSTRING, 0, (LPARAM)LANGNAME[i]); SendMessageW(sLang, CB_SETCURSEL, LANG, 0); y += SC(44);
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_UI), 0);
    { const int ts[3] = {S_UI_COLOR, S_UI_MONO, S_UI_LIGHT}; int bw = SC(96);
      for (int i = 0; i < 3; i++) sTheme[i] = dlgButton(d, ID_D_FIRST + 2 + i, M + LW + i * (bw + SC(4)), y, bw, SC(30), T(ts[i]), themeNow() == i ? BS_J_SEGON : BS_J_SEGOFF);
      for (int k = 0; k < NPTH; k++) {   /* 플러그인이 넣은 테마 (API 2) — 한 줄에 셋씩 아래로 */
          if (k % 3 == 0) y += SC(34);
          dlgButton(d, ID_D_FIRST + 60 + k, M + LW + (k % 3) * (bw + SC(4)), y, bw, SC(30), PTH[k].name, themeNow() == 3 + k ? BS_J_SEGON : BS_J_SEGOFF); } }
    y += SC(44);
    { int first = 1;   /* 플러그인 표시 설정 (host->option) — 이름 = 플러그인이 준 글 */
      for (int k = 0; k < NPOPT; k++) { if (!POPT[k].reg) continue;
          if (first) { dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_PLOPT), 0); first = 0; }
          dlgButton(d, ID_D_FIRST + 80 + k, M + LW, y, fw, SC(30), POPT[k].label, POPT[k].val ? BS_J_CHKON : BS_J_CHKOFF); y += SC(34); }
      if (!first) y += SC(10); }
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_FONT), 0);   /* 편집기 글꼴 · 가져오기 */
    { int iw = SC(150); sFont = dlgCombo(d, ID_D_FIRST + 160, M + LW, y, fw - iw - SC(8)); fontComboFill();
      dlgButton(d, ID_D_FIRST + 161, M + LW + fw - iw, y, iw, SC(30), T(S_FONT_IMPORT), BS_J_PLAIN); y += SC(44); }
    tabMark(d, 0); yEnd = y; y = y0;   /* ── 기능 ── */
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_RUN), 0);
    sSepCon = dlgButton(d, ID_D_FIRST + 9, M + LW, y, fw, SC(30), T(S_SEPCON), CFG.sepCon ? BS_J_CHKON : BS_J_CHKOFF);
    y += SC(44);
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_UPD), 0);
    sMajor = dlgButton(d, ID_D_FIRST + 45, M + LW, y, fw, SC(30), T(S_MAJORUPD), UPD_MAJOR ? BS_J_CHKON : BS_J_CHKOFF);
    y += SC(44);
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_AUTOSAVE), 0);   /* 자동 저장: 끔 · 1 · 2 (기본) · 5 · 10 분 */
    { int bw = SC(86);
      for (int i = 0; i < 5; i++) { wchar_t t[32]; if (AUTOSAVE_OPT[i]) _snwprintf(t, 32, T(S_AS_MIN), AUTOSAVE_OPT[i]); else wcsncpy(t, T(S_AS_OFF), 31); t[31] = 0;
          sAuto[i] = dlgButton(d, ID_D_FIRST + 140 + i, M + LW + i * (bw + SC(4)), y, bw, SC(30), t, AUTOSAVE == AUTOSAVE_OPT[i] ? BS_J_SEGON : BS_J_SEGOFF); } }
    y += SC(34); y += dlgLabelFit(d, M + LW, y, fw, SC(18), T(S_AS_HINT), 1) + SC(14);
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_DIRSYNC), 0);   /* 폴더 새로고침: 끔 · 1 · 3 (기본) · 10 · 30 초 */
    { int bw = SC(86);
      for (int i = 0; i < 5; i++) { wchar_t t[32]; if (DIRSYNC_OPT[i]) _snwprintf(t, 32, T(S_DS_SEC), DIRSYNC_OPT[i]); else wcsncpy(t, T(S_AS_OFF), 31); t[31] = 0;
          sDsync[i] = dlgButton(d, ID_D_FIRST + 170 + i, M + LW + i * (bw + SC(4)), y, bw, SC(30), t, DIRSYNC == DIRSYNC_OPT[i] ? BS_J_SEGON : BS_J_SEGOFF); } }
    y += SC(34); y += dlgLabelFit(d, M + LW, y, fw, SC(18), T(S_DS_HINT), 1) + SC(14);
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_RAM), 0);
    { int bw = SC(150);
      sRamSeg[0] = dlgButton(d, ID_D_FIRST + 5, M + LW, y, bw, SC(30), T(S_RAM_AUTO), BS_J_SEGOFF);
      sRamSeg[1] = dlgButton(d, ID_D_FIRST + 6, M + LW + bw + SC(4), y, SC(110), SC(30), T(S_RAM_SET), BS_J_SEGOFF); }
    y += SC(38);
    { static int reg; HINSTANCE hi = GetModuleHandleW(NULL);
      if (!reg) { WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = SliderProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_HAND); wc.lpszClassName = L"JBDevSlider"; RegisterClassExW(&wc); reg = 1; }
      sRamSl = CreateWindowExW(0, L"JBDevSlider", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, M + LW, y, fw - SC(130), SC(28), d, (HMENU)(INT_PTR)(ID_D_FIRST + 7), hi, NULL);
      SetWindowLongPtrW(sRamSl, GWLP_USERDATA, CFG.ram ? CFG.ram / 128 : 8);
      sRamVal = dlgEdit(d, ID_D_FIRST + 8, M + LW + fw - SC(118), y - SC(1), SC(80), L"");
      SetWindowLongPtrW(sRamVal, GWL_STYLE, GetWindowLongPtrW(sRamVal, GWL_STYLE) | ES_NUMBER | ES_RIGHT); SendMessageW(sRamVal, EM_SETLIMITTEXT, 4, 0);
      dlgLabel(d, M + LW + fw - SC(32), y + SC(5), SC(32), SC(20), L"MB", 1); }
    ramShow();
    y += SC(36);
    { wchar_t h[64]; _snwprintf(h, 64, L"128 MB ~ 8192 MB"); h[63] = 0; dlgLabel(d, M + LW, y, fw, SC(18), h, 1); y += SC(22); }
    y += dlgLabelFit(d, M + LW, y, fw, SC(66), T(S_RAM_HINT), 1) + SC(14);
    if (NPLSET) {   /* 플러그인 설정 단추 (host->setting · 0.9.5a) — 한 줄에 둘씩 */
        dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_PLSET), 0); int bw = (fw - SC(8)) / 2;
        for (int k = 0; k < NPLSET; k++) { if (k && k % 2 == 0) y += SC(36); dlgButton(d, ID_D_FIRST + 120 + k, M + LW + (k % 2) * (bw + SC(8)), y, bw, SC(30), PLSET[k].label, BS_J_PLAIN); }
        y += SC(44);
    }
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_IMPORTANT), 0);   /* 중요 설정 = 따로 창 (단추로 들어감) */
    dlgButton(d, ID_D_FIRST + 37, M + LW, y, SC(150), SC(30), T(S_PLAPPLY_GO), BS_J_PLAIN); y += SC(30) + SC(20);
    tabMark(d, 1); if (y > yEnd) yEnd = y; y = y0;   /* ── 사운드 ── */
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_AMB), 0);
    { wchar_t nm[MAX_PATH]; if (AMBPATH[0]) ambTitle(nm, MAX_PATH); else wcscpy(nm, T(S_AMB_NONE));
      sAmbName = dlgLabel(d, M + LW, y + SC(6), fw, SC(20), nm, AMBPATH[0] ? 0 : 1); y += SC(32);
      dlgButton(d, ID_D_FIRST + 150, M + LW, y, SC(130), SC(30), T(S_AMB_PICK), BS_J_PLAIN);
      sAmbPlay = dlgButton(d, ID_D_FIRST + 151, M + LW + SC(138), y, SC(100), SC(30), T(AMBPLAYING ? S_AMB_STOP : S_AMB_PLAY), AMBPLAYING ? BS_J_PRIMARY : BS_J_PLAIN);
      dlgButton(d, ID_D_FIRST + 152, M + LW + SC(246), y, SC(100), SC(30), T(S_AMB_CLEAR), BS_J_PLAIN); y += SC(38);
      y += dlgLabelFit(d, M + LW, y, fw, SC(18), T(S_AMB_HINT), 1) + SC(18); }
    {   /* 볼륨 슬라이더 둘 (0 ~ 100) */
        const int lab[2] = {S_VOL_AMB, S_VOL_PROJ}; HINSTANCE hi = GetModuleHandleW(NULL);
        for (int k = 0; k < 2; k++) {
            dlgLabel(d, M, y + SC(4), LW, SC(20), T(lab[k]), 0);
            HWND sl = CreateWindowExW(0, L"JBDevSlider", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, M + LW, y, fw - SC(60), SC(28), d, (HMENU)(INT_PTR)(ID_D_FIRST + 153 + k), hi, NULL);
            SetPropW(sl, L"slmin1", (HANDLE)(INT_PTR)1); SetPropW(sl, L"slmax", (HANDLE)(INT_PTR)100); SetWindowLongPtrW(sl, GWLP_USERDATA, k ? PROJVOL : AMBVOL);
            wchar_t v[16]; _snwprintf(v, 16, L"%d%%", k ? PROJVOL : AMBVOL); v[15] = 0; HWND vl = dlgLabel(d, M + LW + fw - SC(52), y + SC(4), SC(52), SC(20), v, 1);
            if (k) { sProjVol = sl; sProjVolL = vl; } else { sAmbVol = sl; sAmbVolL = vl; }
            y += SC(40);
        }
        y += dlgLabelFit(d, M + LW, y, fw, SC(18), T(S_VOL_HINT), 1) + SC(14);
    }
    tabMark(d, 4); if (y > yEnd) yEnd = y; y = y0;   /* ── 패치 노트 ── */
    {   /* 패치 노트 (0.8.9 부터) — NATDIR\\patchnotes-<언어>.txt (원본 = 이 파일 · 버전마다 맨 위에 덧붙임) · 읽기 전용 · 스크롤 */
        int ph = yEnd - SC(20) - y0; if (ph < SC(460)) ph = SC(460);
        wchar_t pp[MAX_PATH]; _snwprintf(pp, MAX_PATH, L"%ls\\patchnotes-%ls.txt", NATDIR, LANGCODE[LANG]); pp[MAX_PATH - 1] = 0;
        if (!fileExists(pp)) { _snwprintf(pp, MAX_PATH, L"%ls\\patchnotes-ko.txt", NATDIR); pp[MAX_PATH - 1] = 0; }
        DWORD n = 0; char *b = NATDIR[0] ? readFileA(pp, &n) : NULL; wchar_t *w = b ? utf8ToEdit(b, (int)n) : _wcsdup(L"-"); free(b);
        HWND e = CreateWindowExW(0, L"EDIT", w, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, M, y, W - 2 * M, ph, d, (HMENU)(INT_PTR)(ID_D_FIRST + 10), GetModuleHandleW(NULL), NULL);
        SendMessageW(e, WM_SETFONT, (WPARAM)hFontUI, TRUE); SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(SC(8), SC(8))); darkScroll(e); free(w);
        y += ph + SC(20);
    }
    tabMark(d, 2); if (y > yEnd) yEnd = y; y = y0;   /* ── 버그 제보 ── */
    {
        y += dlgLabelFit(d, M, y, W - 2 * M, SC(60), T(S_BUG_HINT), 1) + SC(12);
        dlgLabel(d, M, y, W - 2 * M, SC(20), T(S_BUG_INFO), 0); y += SC(26);
        wchar_t info[1200]; bugInfo(info, 1200);
        HWND e = CreateWindowExW(0, L"EDIT", info, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, M, y, W - 2 * M, SC(110), d, (HMENU)(INT_PTR)(ID_D_FIRST + 44), GetModuleHandleW(NULL), NULL);
        SendMessageW(e, WM_SETFONT, (WPARAM)hFontUI, TRUE); SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(SC(8), SC(8))); y += SC(110) + SC(16);
        dlgButton(d, ID_D_FIRST + 42, M, y, SC(190), SC(30), T(S_BUG_OPEN), BS_J_PRIMARY);
        dlgButton(d, ID_D_FIRST + 43, M + SC(198), y, SC(150), SC(30), T(S_BUG_COPY), BS_J_PLAIN); y += SC(30) + SC(20);
    }
    tabMark(d, 3); if (y > yEnd) yEnd = y; y = yEnd;
    wchar_t v[96]; _snwprintf(v, 96, T(S_VERSION), L"1.7", JDH_VER_W); v[95] = 0;
    dlgLabel(d, M, y + SC(8), W - 2 * M - SC(100), SC(18), v, 1);
    dlgButton(d, IDOK, W - M - SC(88), y, SC(88), SC(30), T(S_CLOSE), BS_J_PRIMARY); y += SC(30) + SC(16);
    tabMark(d, 8); setTab(d, sTab);   /* 아래 줄 (버전 · 닫기) 은 늘 보임 */
    dlgFit(d, y); return d;
}
static void devRestart(void) {   /* 복구 설치 · 저장 및 재시작 · 쓰던 플러그인 새 판 뒤: 새 jbdev.exe 로 다시 엶 (--safe 없이) */
    wchar_t exe[MAX_PATH]; static wchar_t again[MAX_PATH + 32]; GetModuleFileNameW(NULL, exe, MAX_PATH);
    _snwprintf(again, MAX_PATH + 32, L"\"%ls\" --no-update", exe); again[MAX_PATH + 31] = 0;
    STARTUPINFOW s2; PROCESS_INFORMATION p2; ZeroMemory(&s2, sizeof s2); s2.cb = sizeof s2; ZeroMemory(&p2, sizeof p2);
    if (askSaveAll() && CreateProcessW(exe, again, NULL, NULL, FALSE, 0, NULL, NULL, &s2, &p2)) { CloseHandle(p2.hThread); CloseHandle(p2.hProcess); DestroyWindow(hMain); }
}
static void cmdSettings(void) {
    sRestart = 0;
    do { sReopen = 0; DlgCtx c = {0, 0, setCmd}; HWND d = buildSettings(&c); dlgRun(d, &c, NULL); } while (sReopen && !sRestart);
    if (sRestart) devRestart();
}
/* ================= ☰ → 포트 열기 (PortBreaker · jdh port) =================
 *   진단 · 목록 · 방화벽 · 공유기 페이지 = jdh port … 를 창 없이 돌려 결과를 칸에 (뒤 스레드 → ID_PB_DONE)
 *   포트 열기 = jdh port open <포트> --hold 를 자식으로 둠 (표준 입력 파이프) — 포트 닫기 · Dev. 를 닫으면 파이프가 닫혀 공유기에서 지움
 *   영구 = --forever (Dev. 를 닫아도 남음 · 포트 닫기로 지움) */
enum { ID_PB_PORT = 650, ID_PB_PROTO, ID_PB_KEEP, ID_PB_CHECK, ID_PB_OPEN, ID_PB_CLOSE, ID_PB_LIST, ID_PB_FW, ID_PB_ROUTER, ID_PB_OUT, ID_PB_DONE, ID_PB_HELD };
typedef struct { HANDLE proc, in; int port, udp; } PbHold;
static PbHold PBH[8];
static HWND pbDlg, pbOut, pbHeldL, pbKeepB; static int pbKeep, pbBusy, pbOp;   /* pbOp: 1 = 공유기 페이지 (끝나면 브라우저로) */
static wchar_t *pbText;   /* 뒤 스레드가 만든 결과 (ID_PB_DONE 에서 칸으로 · 받은 쪽이 free) */
static CRITICAL_SECTION pbCs; static int pbCsInit;
typedef struct { wchar_t cmd[MAX_PATH * 2]; int hold, slot; } PbJob;
static void pbPost(char *buf, DWORD n) {
    wchar_t *w = utf8ToEdit(buf ? buf : "", buf ? (int)n : 0);
    EnterCriticalSection(&pbCs); free(pbText); pbText = w; LeaveCriticalSection(&pbCs);
    if (pbDlg) PostMessageW(pbDlg, WM_COMMAND, ID_PB_DONE, 0);
}
static DWORD WINAPI pbThread(LPVOID a) {
    PbJob *j = a; SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE}; HANDLE rd, wr, inR = NULL, inW = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 0)) { if (j->hold) PBH[j->slot].proc = NULL; free(j); pbPost(NULL, 0); return 0; }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    if (j->hold && CreatePipe(&inR, &inW, &sa, 0)) SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    STARTUPINFOW si; ZeroMemory(&si, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = inR ? inR : nul;
    PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof pi);
    envGuard(); BOOL ok = CreateProcessW(NULL, j->cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, PROJ[0] ? PROJ : NULL, &si, &pi);
    CloseHandle(wr); if (inR) CloseHandle(inR); if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) { static char e[] = "✖ jdh.exe 를 띄우지 못했습니다"; CloseHandle(rd); if (inW) CloseHandle(inW); if (j->hold) PBH[j->slot].proc = NULL; free(j); pbPost(e, (DWORD)strlen(e)); return 0; }
    CloseHandle(pi.hThread);
    if (j->hold) { PBH[j->slot].proc = pi.hProcess; PBH[j->slot].in = inW; }
    size_t cap = 4096, len = 0; char *buf = malloc(cap); int posted = 0; DWORD got;
    while (ReadFile(rd, buf + len, (DWORD)(cap - len - 1), &got, NULL) && got) {
        len += got; buf[len] = 0; if (cap - len < 1024 && cap < (1u << 20)) { cap *= 2; buf = realloc(buf, cap); }
        if (j->hold && !posted && strstr(buf, "\xec\x97\xb4\xec\x96\xb4 \xeb\x91\x90\xeb\x8a\x94 \xec\xa4\x91")) { posted = 1; pbPost(buf, (DWORD)len); }   /* "열어 두는 중" = 열림 */
        if (cap - len < 2) len = 0;   /* 너무 길면 버림 (열어 둔 동안) */
    }
    buf[len] = 0; CloseHandle(rd);
    if (!j->hold) { WaitForSingleObject(pi.hProcess, 5000); CloseHandle(pi.hProcess); pbPost(buf, (DWORD)len); }
    else {   /* 끝남 (포트 닫기 · 실패) — 자리를 비움 */
        EnterCriticalSection(&pbCs); if (PBH[j->slot].proc == pi.hProcess) { if (PBH[j->slot].in) CloseHandle(PBH[j->slot].in); PBH[j->slot].proc = PBH[j->slot].in = NULL; } LeaveCriticalSection(&pbCs);
        CloseHandle(pi.hProcess); pbPost(buf, (DWORD)len);
    }
    free(buf); free(j); return 0;
}
static int pbPortOf(int *udp) {
    wchar_t b[16]; GetDlgItemTextW(pbDlg, ID_PB_PORT, b, 16); int p = _wtoi(b);
    *udp = (int)SendDlgItemMessageW(pbDlg, ID_PB_PROTO, CB_GETCURSEL, 0, 0) == 1;
    return p >= 1 && p <= 65535 ? p : 0;
}
static void pbHeldShow(void) {
    wchar_t t[256] = L""; int n = 0;
    for (int i = 0; i < 8; i++) if (PBH[i].proc) { size_t L = wcslen(t); _snwprintf(t + L, 256 - L, L"%ls%ls %d", n++ ? L" · " : L"", PBH[i].udp ? L"UDP" : L"TCP", PBH[i].port); t[255] = 0; }
    wchar_t m[400]; if (n) _snwprintf(m, 400, T(S_PB_HELD), t); else wcscpy(m, T(S_PB_NONE)); m[399] = 0;
    if (pbHeldL) SetWindowTextW(pbHeldL, m);
}
static void pbRun(const wchar_t *args, int hold, int port, int udp) {
    if (pbBusy) return;
    wchar_t jdh[MAX_PATH]; if (!jdhPath(jdh)) return;
    PbJob *j = calloc(1, sizeof *j); _snwprintf(j->cmd, MAX_PATH * 2, L"\"%ls\" port %ls", jdh, args); j->cmd[MAX_PATH * 2 - 1] = 0; j->hold = hold;
    if (hold) { j->slot = -1; for (int i = 0; i < 8; i++) if (!PBH[i].proc) { j->slot = i; break; } if (j->slot < 0) { free(j); return; } PBH[j->slot].port = port; PBH[j->slot].udp = udp; PBH[j->slot].proc = INVALID_HANDLE_VALUE; }
    pbBusy = 1; SetWindowTextW(pbOut, T(S_PB_BUSY));
    HANDLE th = CreateThread(NULL, 0, pbThread, j, 0, NULL); if (th) CloseHandle(th); else { if (hold) PBH[j->slot].proc = NULL; pbBusy = 0; free(j); }
}
static int pbCmd(HWND d, int id, int code) {
    (void)code; int udp = 0, port = pbPortOf(&udp); wchar_t a[96];
    const wchar_t *pr = udp ? L" udp" : L"";
    if (id == ID_PB_DONE) {
        EnterCriticalSection(&pbCs); wchar_t *w = pbText; pbText = NULL; LeaveCriticalSection(&pbCs);
        pbBusy = 0; if (w) { SetWindowTextW(pbOut, w); if (pbOp == 1) { wchar_t *u = wcsstr(w, L"http://"); if (u) { wchar_t url[128]; int k = 0; while (u[k] && u[k] > L' ' && k < 127) { url[k] = u[k]; k++; } url[k] = 0; ShellExecuteW(hMain, L"open", url, NULL, NULL, SW_SHOWNORMAL); } } free(w); }
        pbOp = 0; pbHeldShow(); return 0;
    }
    if (id == ID_PB_KEEP) { pbKeep = !pbKeep; SetWindowLongPtrW(pbKeepB, GWLP_USERDATA, pbKeep ? BS_J_CHKON : BS_J_CHKOFF); InvalidateRect(pbKeepB, NULL, FALSE); return 0; }
    if (id >= ID_PB_CHECK && id <= ID_PB_FW && id != ID_PB_LIST && !port) { SetWindowTextW(pbOut, L"✖ 1 ~ 65535"); return 0; }
    if (id == ID_PB_CHECK) { _snwprintf(a, 96, L"%d%ls", port, pr); pbRun(a, 0, 0, 0); }
    else if (id == ID_PB_LIST) pbRun(L"list", 0, 0, 0);
    else if (id == ID_PB_FW) { _snwprintf(a, 96, L"firewall %d%ls", port, pr); pbRun(a, 0, 0, 0); }
    else if (id == ID_PB_ROUTER) { pbOp = 1; pbRun(L"router", 0, 0, 0); }
    else if (id == ID_PB_OPEN) {
        for (int i = 0; i < 8; i++) if (PBH[i].proc && PBH[i].port == port && PBH[i].udp == udp) return 0;   /* 이미 열어 둠 */
        _snwprintf(a, 96, L"open %d%ls %ls", port, pr, pbKeep ? L"--forever" : L"--hold"); pbRun(a, !pbKeep, port, udp);
    }
    else if (id == ID_PB_CLOSE) {
        for (int i = 0; i < 8; i++) if (PBH[i].proc && PBH[i].proc != INVALID_HANDLE_VALUE && PBH[i].port == port && PBH[i].udp == udp) {   /* 열어 둔 것: 파이프를 닫으면 jdh 가 지우고 끝남 → 스레드가 결과를 보냄 */
            EnterCriticalSection(&pbCs); if (PBH[i].in) { CloseHandle(PBH[i].in); PBH[i].in = NULL; } LeaveCriticalSection(&pbCs);
            pbBusy = 1; SetWindowTextW(pbOut, T(S_PB_BUSY)); return 0;
        }
        _snwprintf(a, 96, L"close %d%ls", port, pr); pbRun(a, 0, 0, 0);
    }
    (void)d; return 0;
}
static int pbDefPort(void) {   /* 프로젝트의 serverSettings.json 의 "port" (없으면 7000) */
    int port = 7000; if (!PROJ[0]) return port;
    wchar_t f[MAX_PATH]; _snwprintf(f, MAX_PATH, L"%ls\\serverSettings.json", PROJ); f[MAX_PATH - 1] = 0;
    DWORD n = 0; char *b = readFileA(f, &n); if (!b) return port;
    char *q = strstr(b, "\"port\""); if (q) { q = strchr(q, ':'); if (q) { int p = atoi(q + 1); if (p >= 1 && p <= 65535) port = p; } }
    free(b); return port;
}
static HWND buildPort(DlgCtx *c) {
    if (!pbCsInit) { InitializeCriticalSection(&pbCs); pbCsInit = 1; }
    int W = SC(640), M = SC(20), y = SC(18);
    HWND d = dlgNew(T(S_PB_TITLE), W, SC(560), c); pbDlg = d;
    dlgLabel(d, M, y + SC(6), SC(56), SC(20), T(S_PB_PORT), 0);
    wchar_t ps[16]; _snwprintf(ps, 16, L"%d", pbDefPort()); dlgEdit(d, ID_PB_PORT, M + SC(56), y, SC(96), ps);
    HWND cb = dlgCombo(d, ID_PB_PROTO, M + SC(164), y, SC(88)); SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"TCP"); SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"UDP"); SendMessageW(cb, CB_SETCURSEL, 0, 0);
    pbKeepB = dlgButton(d, ID_PB_KEEP, M + SC(266), y, W - 2 * M - SC(266), SC(30), T(S_PB_KEEP), pbKeep ? BS_J_CHKON : BS_J_CHKOFF); y += SC(44);
    {   static const int ids[6] = {ID_PB_CHECK, ID_PB_OPEN, ID_PB_CLOSE, ID_PB_LIST, ID_PB_FW, ID_PB_ROUTER}, tr[6] = {S_PB_CHECK, S_PB_OPEN, S_PB_CLOSE, S_PB_LIST, S_PB_FW, S_PB_ROUTER};
        int bw = (W - 2 * M - SC(6) * 5) / 6;
        for (int i = 0; i < 6; i++) dlgButton(d, ids[i], M + i * (bw + SC(6)), y, bw, SC(30), T(tr[i]), i == 1 ? BS_J_PRIMARY : BS_J_PLAIN);
    }
    y += SC(42);
    pbHeldL = dlgLabel(d, M, y, W - 2 * M, SC(20), L"", 3); pbHeldShow(); y += SC(26);
    pbOut = CreateWindowExW(0, L"EDIT", T(S_PB_HINT), WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL, M, y, W - 2 * M, SC(330), d, (HMENU)(INT_PTR)ID_PB_OUT, GetModuleHandleW(NULL), NULL);
    SendMessageW(pbOut, WM_SETFONT, (WPARAM)hFontLog, TRUE); SendMessageW(pbOut, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(SC(8), SC(8))); darkScroll(pbOut);
    y += SC(330) + SC(14);
    dlgLabel(d, M, y + SC(6), W - 2 * M - SC(110), SC(20), L"serverSettings.json: \"upnp\": true", 1);
    dlgButton(d, IDOK, W - M - SC(88), y, SC(88), SC(30), T(S_CLOSE), BS_J_PLAIN); y += SC(30) + SC(16);
    dlgFit(d, y); return d;
}
static int pbDlgCmd(HWND d, int id, int code) { if (id == IDOK) return 1; return pbCmd(d, id, code); }
static void cmdPort(void) {
    DlgCtx c = {0, 0, pbDlgCmd}; HWND d = buildPort(&c);
    PostMessageW(d, WM_COMMAND, ID_PB_CHECK, 0);   /* 열자마자 진단 */
    dlgRun(d, &c, NULL); pbDlg = pbOut = pbHeldL = pbKeepB = NULL;
}
static const wchar_t *ramArg(void) { static wchar_t a[24]; if (!CFG.ram) return L""; _snwprintf(a, 24, L" --ram %d", CFG.ram); a[23] = 0; return a; }
static void cmdHtml(void) { wchar_t a[96]; _snwprintf(a, 96, L"build html --lang %ls%ls", LANGCODE[LANG], ramArg()); a[95] = 0; runJdhCmd(a, L"jdh build html"); }

/* ================= ☰ → APK 로 변환 (웹 판 exportApk 와 같은 칸 · jdh build apk) ================= */
typedef struct { wchar_t label[128], pkg[128], vname[32], ori[16], icon[MAX_PATH]; long vcode; int aab; } ApkCfg;
static ApkCfg AC;
static void apkCfgPath(wchar_t *out) { wchar_t n[MAX_PATH]; _snwprintf(n, MAX_PATH, L"apk-%ls.cfg", baseName(PROJ)); n[MAX_PATH - 1] = 0; if (!appPath(n, out)) out[0] = 0; }
static void projName(wchar_t *out) {   /* project.jbs 의 name (없으면 폴더 이름) */
    wcsncpy(out, baseName(PROJ), 127); out[127] = 0;
    wchar_t jbs[MAX_PATH]; _snwprintf(jbs, MAX_PATH, L"%ls\\project.jbs", PROJ); jbs[MAX_PATH - 1] = 0;
    DWORD n; char *b = readFileA(jbs, &n); if (!b) return;
    for (char *ln = strtok(b, "\r\n"); ln; ln = strtok(NULL, "\r\n")) { char *q = ln; while (*q == ' ' || *q == '\t') q++;
        if (!strncmp(q, "name", 4) && (q[4] == ' ' || q[4] == '=' || q[4] == '\t')) { char *e = strchr(q, '='); if (e) { e++; while (*e == ' ' || *e == '\t') e++; char *z = e + strlen(e); while (z > e && (z[-1] == ' ' || z[-1] == '\t')) *--z = 0; if (*e) MultiByteToWideChar(CP_UTF8, 0, e, -1, out, 128); } } }
    free(b);
}
static void apkPkgOf(const wchar_t *name, wchar_t *out) {   /* 웹 판 apkPkgOf 와 같은 규칙 */
    wchar_t s[40]; int n = 0;
    for (const wchar_t *p = name; *p && n < 30; p++) { wchar_t c = *p; if (c >= L'A' && c <= L'Z') c += 32; if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9')) s[n++] = c; }
    s[n] = 0;
    if (n && s[0] >= L'a' && s[0] <= L'z') { _snwprintf(out, 128, L"com.jawbreaker.%ls", s); return; }
    unsigned h = 0; for (const wchar_t *p = name; *p; p++) { unsigned cp = *p; if (cp >= 0xD800 && cp < 0xDC00 && p[1] >= 0xDC00 && p[1] < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (p[1] - 0xDC00); p++; } h = h * 31 + cp; }
    wchar_t b36[16]; int k = 0; do { int dd = h % 36; b36[k++] = (wchar_t)(dd < 10 ? L'0' + dd : L'a' + dd - 10); h /= 36; } while (h); b36[k] = 0;
    for (int i = 0; i < k / 2; i++) { wchar_t t = b36[i]; b36[i] = b36[k - 1 - i]; b36[k - 1 - i] = t; }
    _snwprintf(out, 128, L"com.jawbreaker.game%ls", b36);
}
static void apkCfgLoad(void) {
    wchar_t nm[128]; projName(nm); ZeroMemory(&AC, sizeof AC);
    wcscpy(AC.label, nm); apkPkgOf(nm, AC.pkg); wcscpy(AC.vname, L"1.0"); wcscpy(AC.ori, L"auto"); AC.vcode = 0;
    wchar_t p[MAX_PATH]; apkCfgPath(p); if (!p[0]) return;
    DWORD n; char *b = readFileA(p, &n); if (!b) return;
    for (char *ln = strtok(b, "\r\n"); ln; ln = strtok(NULL, "\r\n")) {
        char *eq = strchr(ln, '='); if (!eq) continue; *eq++ = 0; wchar_t v[MAX_PATH]; MultiByteToWideChar(CP_UTF8, 0, eq, -1, v, MAX_PATH);
        if (!strcmp(ln, "label")) wcsncpy(AC.label, v, 127); else if (!strcmp(ln, "pkg")) wcsncpy(AC.pkg, v, 127); else if (!strcmp(ln, "vname")) wcsncpy(AC.vname, v, 31);
        else if (!strcmp(ln, "ori")) wcsncpy(AC.ori, v, 15); else if (!strcmp(ln, "icon")) wcsncpy(AC.icon, v, MAX_PATH - 1); else if (!strcmp(ln, "vcode")) AC.vcode = atol(eq); else if (!strcmp(ln, "aab")) AC.aab = atol(eq) != 0;
    }
    free(b);
}
static void apkCfgSave(void) {
    wchar_t p[MAX_PATH]; apkCfgPath(p); if (!p[0]) return;
    wchar_t t[2048]; _snwprintf(t, 2048, L"label=%ls\r\npkg=%ls\r\nvcode=%ld\r\nvname=%ls\r\nori=%ls\r\nicon=%ls\r\naab=%d\r\n", AC.label, AC.pkg, AC.vcode, AC.vname, AC.ori, AC.icon, AC.aab); t[2047] = 0;
    DWORD n; char *b = wideToUtf8(t, &n); writeFileA(p, b, n); free(b);
}
static int pkgOk(const wchar_t *p) {
    int parts = 0;
    for (;;) { if (!((*p >= L'a' && *p <= L'z') || (*p >= L'A' && *p <= L'Z'))) return 0; while ((*p >= L'a' && *p <= L'z') || (*p >= L'A' && *p <= L'Z') || (*p >= L'0' && *p <= L'9') || *p == L'_') p++; parts++; if (!*p) break; if (*p != L'.') return 0; p++; }
    return parts >= 2;
}
static void keyPath(wchar_t *out) { DWORD n = GetEnvironmentVariableW(L"JDH_APK_KEY", out, MAX_PATH); if (n && n < MAX_PATH) return; if (!appPath(L"apk-key.json", out)) out[0] = 0; }
static void keyInfo(wchar_t *out, int n) {   /* 서명 키가 있는지 · 만든 날 */
    wchar_t p[MAX_PATH]; keyPath(p); DWORD len; char *b = p[0] ? readFileA(p, &len) : NULL;
    if (!b) { wcsncpy(out, T(S_KEY_NONE), n - 1); out[n - 1] = 0; return; }
    wchar_t day[32] = L"-"; char *m = strstr(b, "\"made\"");
    if (m && (m = strchr(m, ':'))) { double ms = atof(m + 1); if (ms > 0) { ULONGLONG ft = (ULONGLONG)(ms * 10000.0) + 116444736000000000ULL; FILETIME f = {(DWORD)ft, (DWORD)(ft >> 32)}, lf; SYSTEMTIME st; FileTimeToLocalFileTime(&f, &lf); FileTimeToSystemTime(&lf, &st); _snwprintf(day, 32, L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay); } }
    free(b); _snwprintf(out, n, T(S_KEY_HAVE), day); out[n - 1] = 0;
}
static wchar_t ICONS[64][MAX_PATH]; static int NICON;
static void findPngs(const wchar_t *dir, const wchar_t *rel, int depth) {
    if (depth > 6 || NICON >= 64) return;
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd); if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.') continue;
        wchar_t full[MAX_PATH], r2[MAX_PATH]; _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName); _snwprintf(r2, MAX_PATH, L"%ls%ls%ls", rel, rel[0] ? L"/" : L"", fd.cFileName); full[MAX_PATH - 1] = r2[MAX_PATH - 1] = 0;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (!(depth == 0 && (!_wcsicmp(fd.cFileName, L"build") || !_wcsicmp(fd.cFileName, L"ext")))) findPngs(full, r2, depth + 1); }
        else { size_t L = wcslen(fd.cFileName); if (L > 4 && !_wcsicmp(fd.cFileName + L - 4, L".png") && NICON < 64) wcscpy(ICONS[NICON++], r2); }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
static HWND aLabel, aPkg, aCode, aVer, aOri, aIcon, aKind, aKey, aErr;
static void apkStart(void) {   /* AC 대로 jdh build apk */
    wchar_t lab[128]; wcscpy(lab, AC.label); for (wchar_t *q = lab; *q; q++) if (*q == L'"') *q = L'\'';
    wchar_t a[1600]; _snwprintf(a, 1600, L"build %ls --label \"%ls\" --pkg %ls --version-code %ld --version-name \"%ls\" --orientation %ls%ls%ls%ls --lang %ls%ls",
        AC.aab ? L"aab" : L"apk", lab, AC.pkg, AC.vcode, AC.vname, AC.ori, AC.icon[0] ? L" --icon \"" : L"", AC.icon, AC.icon[0] ? L"\"" : L"", LANGCODE[LANG], ramArg()); a[1599] = 0;
    runJdhCmd(a, AC.aab ? L"jdh build aab" : L"jdh build apk");
}
static int apkCmd(HWND d, int id, int code) {
    (void)code;
    if (id == ID_D_FIRST + 10 || id == ID_D_FIRST + 11) {   /* 키 내보내기 · 가져오기 */
        wchar_t kp[MAX_PATH]; keyPath(kp);
        wchar_t f[MAX_PATH] = L"jawbreaker-apk-key.json"; OPENFILENAMEW o; ZeroMemory(&o, sizeof o); o.lStructSize = sizeof o; o.hwndOwner = d; o.lpstrFile = f; o.nMaxFile = MAX_PATH; o.lpstrFilter = L"JSON\0*.json\0\0";
        if (id == ID_D_FIRST + 10) { o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR; o.lpstrDefExt = L"json"; if (GetSaveFileNameW(&o)) { if (CopyFileW(kp, f, FALSE)) { wchar_t m[MAX_PATH + 64]; _snwprintf(m, MAX_PATH + 64, T(S_KEY_SAVED), f); m[MAX_PATH + 63] = 0; SetWindowLongPtrW(aErr, GWLP_USERDATA, 3); SetWindowTextW(aErr, m); } else { SetWindowLongPtrW(aErr, GWLP_USERDATA, 2); SetWindowTextW(aErr, T(S_KEY_FAIL)); } } }
        else { f[0] = 0; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR; if (GetOpenFileNameW(&o)) {
            wchar_t args[MAX_PATH + 32]; _snwprintf(args, MAX_PATH + 32, L"apk-key import \"%ls\"", f); args[MAX_PATH + 31] = 0; DWORD rc = 1; char out[512];
            int ok = runJdh(BINDIR, args, 0, 20000, out, sizeof out, &rc) && rc == 0;
            SetWindowLongPtrW(aErr, GWLP_USERDATA, ok ? 3 : 2); SetWindowTextW(aErr, ok ? T(S_KEY_DONE) : T(S_KEY_FAIL));
            wchar_t ki[160]; keyInfo(ki, 160); SetWindowTextW(aKey, ki); } }
        InvalidateRect(aErr, NULL, TRUE); return 0;
    }
    if (id != IDOK) return 0;
    ApkCfg n = AC; wchar_t t[64];
    GetWindowTextW(aLabel, n.label, 128); GetWindowTextW(aPkg, n.pkg, 128); GetWindowTextW(aVer, n.vname, 32); GetWindowTextW(aCode, t, 64);
    wchar_t *e; n.vcode = wcstol(t, &e, 10); if (*e) n.vcode = -1;
    static const wchar_t *ORI[3] = {L"auto", L"landscape", L"portrait"}; int oi = (int)SendMessageW(aOri, CB_GETCURSEL, 0, 0); wcscpy(n.ori, ORI[oi >= 0 && oi < 3 ? oi : 0]);
    n.aab = SendMessageW(aKind, CB_GETCURSEL, 0, 0) == 1;
    int ii = (int)SendMessageW(aIcon, CB_GETCURSEL, 0, 0); n.icon[0] = 0; if (ii > 0 && ii <= NICON) wcscpy(n.icon, ICONS[ii - 1]);
    if (!n.label[0]) projName(n.label); if (!n.vname[0]) wcscpy(n.vname, L"1.0");
    if (!pkgOk(n.pkg)) { SetWindowLongPtrW(aErr, GWLP_USERDATA, 2); SetWindowTextW(aErr, T(S_APK_BADPKG)); InvalidateRect(aErr, NULL, TRUE); return 0; }
    if (!(n.vcode >= 1 && n.vcode <= 2100000000)) { SetWindowLongPtrW(aErr, GWLP_USERDATA, 2); SetWindowTextW(aErr, T(S_APK_BADVC)); InvalidateRect(aErr, NULL, TRUE); return 0; }
    AC = n; return 1;
}
static HWND buildApk(DlgCtx *c) {   /* IntelliJ 식 양식 */
    apkCfgLoad(); NICON = 0; findPngs(PROJ, L"", 0);
    int W = SC(560), M = SC(20), LW = SC(170), y = SC(16), fw = W - 2 * M - LW;
    HWND d = dlgNew(T(S_APK_TITLE), W, SC(560), c);
    y += dlgLabelFit(d, M, y, W - 2 * M, SC(40), T(S_APK_DESC), 1) + SC(12);
#define ROWL(txt) dlgLabel(d, M, y + SC(6), LW - SC(8), SC(32), txt, 0)
    ROWL(T(S_APK_KIND)); aKind = dlgCombo(d, ID_D_FIRST + 7, M + LW, y, fw);
    SendMessageW(aKind, CB_ADDSTRING, 0, (LPARAM)T(S_KIND_APK)); SendMessageW(aKind, CB_ADDSTRING, 0, (LPARAM)T(S_KIND_AAB)); SendMessageW(aKind, CB_SETCURSEL, AC.aab, 0); y += SC(38);
    ROWL(T(S_APK_LABEL)); aLabel = dlgEdit(d, ID_D_FIRST + 1, M + LW, y, fw, AC.label); y += SC(38);
    ROWL(T(S_APK_PKG)); aPkg = dlgEdit(d, ID_D_FIRST + 2, M + LW, y, fw, AC.pkg); y += SC(38);
    wchar_t vc[24]; _snwprintf(vc, 24, L"%ld", AC.vcode + 1); vc[23] = 0;
    ROWL(T(S_APK_VCODE)); aCode = dlgEdit(d, ID_D_FIRST + 3, M + LW, y, SC(120), vc); y += SC(38);
    ROWL(T(S_APK_VNAME)); aVer = dlgEdit(d, ID_D_FIRST + 4, M + LW, y, SC(120), AC.vname); y += SC(38);
    ROWL(T(S_APK_ORI)); aOri = dlgCombo(d, ID_D_FIRST + 5, M + LW, y, SC(200));
    SendMessageW(aOri, CB_ADDSTRING, 0, (LPARAM)T(S_ORI_AUTO)); SendMessageW(aOri, CB_ADDSTRING, 0, (LPARAM)T(S_ORI_LAND)); SendMessageW(aOri, CB_ADDSTRING, 0, (LPARAM)T(S_ORI_PORT));
    SendMessageW(aOri, CB_SETCURSEL, !wcscmp(AC.ori, L"landscape") ? 1 : !wcscmp(AC.ori, L"portrait") ? 2 : 0, 0); y += SC(38);
    ROWL(T(S_APK_ICON)); aIcon = dlgCombo(d, ID_D_FIRST + 6, M + LW, y, fw); SendMessageW(aIcon, CB_ADDSTRING, 0, (LPARAM)T(S_ICON_DEF));
    int sel = 0; for (int i = 0; i < NICON; i++) { SendMessageW(aIcon, CB_ADDSTRING, 0, (LPARAM)ICONS[i]); if (!_wcsicmp(ICONS[i], AC.icon) || (!AC.icon[0] && !sel && !_wcsicmp(baseName(ICONS[i]), L"icon.png"))) sel = i + 1; }
    SendMessageW(aIcon, CB_SETCURSEL, sel, 0); y += SC(44);
#undef ROWL
    wchar_t ki[160]; keyInfo(ki, 160); aKey = dlgLabel(d, M, y + SC(6), W - 2 * M - SC(260), SC(20), ki, 1);
    dlgButton(d, ID_D_FIRST + 10, W - M - SC(252), y, SC(122), SC(30), T(S_KEY_EXPORT), BS_J_PLAIN); dlgButton(d, ID_D_FIRST + 11, W - M - SC(122), y, SC(122), SC(30), T(S_KEY_IMPORT), BS_J_PLAIN); y += SC(42);
    aErr = dlgLabel(d, M, y, W - 2 * M, SC(34), L"", 2); y += SC(38);
    dlgButton(d, IDCANCEL, W - M - SC(88) * 2 - SC(8), y, SC(88), SC(30), T(S_CANCELB), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(88), y, SC(88), SC(30), T(S_OKAPK), BS_J_PRIMARY); y += SC(30) + SC(16);
    dlgFit(d, y); return d;
}
static void cmdApk(void) {
    if (!PROJ[0]) { status(L"%ls", T(S_NOPROJ)); return; }
    if (childProc) { status(L"%ls", T(S_BUSY)); return; }
    DlgCtx c = {0, 0, apkCmd}; HWND d = buildApk(&c);
    if (dlgRun(d, &c, aLabel) != IDOK) return;
    apkCfgSave(); apkStart();
}
static void cmdStop(void) {
    if (!childProc) return;
    if (DBGON) dbgSend("stop");
    if (childJob) TerminateJobObject(childJob, 1); else TerminateProcess(childProc, 1);
    logLine(L"%ls", T(S_STOPPED));
}
/* 새 프로젝트: kind 0 = 새 프로그램 (jdh new project · run.bat) · 1 ~ 4 = 새 서버 JawBreaker · Node.js · Python · PHP (jdh new server · server.bat · serverSettings.json) */
static void cmdNewProject(int kind) {
    static const wchar_t *SK[5] = {L"", L"jb", L"node", L"python", L"php"}; if (kind < 0 || kind > 4) kind = 0;
    wchar_t file[MAX_PATH]; wcscpy(file, kind ? L"MyServer" : L"MyProgram"); OPENFILENAMEW o; ZeroMemory(&o, sizeof o);
    o.lStructSize = sizeof o; o.hwndOwner = hMain; o.lpstrFile = file; o.nMaxFile = MAX_PATH; o.lpstrTitle = T(kind ? S_NEWPKIND : S_NEWNAME);
    o.lpstrFilter = L"Jawbreaker\0*.\0\0"; o.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
    if (!GetSaveFileNameW(&o)) return;
    if (dirExists(file) || fileExists(file)) { msgf(MB_ICONWARNING, T(S_EXISTS), file); return; }
    wchar_t jdh[MAX_PATH], cmd[MAX_PATH * 3]; if (!jdhPath(jdh)) return;
    if (kind) _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" new server \"%ls\" %ls", jdh, file, SK[kind]);
    else _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" new project \"%ls\"", jdh, file);
    cmd[MAX_PATH * 3 - 1] = 0;
    STARTUPINFOW si; ZeroMemory(&si, sizeof si); si.cb = sizeof si; PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof pi);
    envGuard(); if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { logLine(T(S_FAILRUN), cmd); return; }
    WaitForSingleObject(pi.hProcess, 30000); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    openProject(file);
}
/* 새 프로젝트 고르기 (마우스 자리에): 새 프로그램 · 새 서버 (JawBreaker · Node.js · Python · PHP) */
static void newProjMenu(void) {
    HMENU m = menuNew(); static wchar_t sv[4][96]; const wchar_t *kn[4] = {L"JawBreaker", L"Node.js", L"Python", L"PHP"}; int ids[4] = {ID_C_SRVJB, ID_C_SRVNODE, ID_C_SRVPY, ID_C_SRVPHP};
    menuAdd(m, ID_C_NEWPROG, L"▶", T(S_NEWPROG), NULL, 0); menuSep(m);
    for (int q = 0; q < 4; q++) { _snwprintf(sv[q], 96, T(S_NEWSRV), kn[q]); sv[q][95] = 0; menuAdd(m, ids[q], L"⇄", sv[q], NULL, 0); }
    POINT pt; GetCursorPos(&pt); TrackPopupMenu(m, TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, hMain, NULL); DestroyMenu(m);
}
/* 콘솔로 변환: 스팀 덱 · 스위치 홈브루 · 정식 이식용 소스 (jdh build deck · switch · port) */
static void consoleMenu(void) {
    if (!PROJ[0]) { status(L"%ls", T(S_NOPROJ)); return; }
    HMENU m = menuNew(); menuAdd(m, ID_C_CNDECK, L"", T(S_CN_DECK), NULL, 0); menuAdd(m, ID_C_CNNRO, L"", T(S_CN_NRO), NULL, 0); menuSep(m);
    menuAdd(m, ID_C_CNPSW, L"", T(S_CN_PSW), NULL, 0); menuAdd(m, ID_C_CNPXB, L"", T(S_CN_PXB), NULL, 0); menuAdd(m, ID_C_CNPPS, L"", T(S_CN_PPS), NULL, 0);
    POINT pt; GetCursorPos(&pt); TrackPopupMenu(m, TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, hMain, NULL); DestroyMenu(m);
}
/* 로그 칸의 "✖ 파일:줄" 을 두 번 누르면 그 파일 · 그 줄로 */
static int logJump(int line) {
    wchar_t buf[2048]; *(WORD*)buf = 2040; int n = (int)SendMessageW(hLog, EM_GETLINE, line, (LPARAM)buf); if (n <= 0) return 0; buf[n] = 0;
    wchar_t full[MAX_PATH]; int ln; if (!parseErr(buf, full, &ln)) return 0;
    if (openFile(full, 0) < 0) return 0;
    gotoLine(ln); return 1;
}

/* ================= 창 — IntelliJ IDEA 식 배치 ================= */
/*   도구 막대 (☰ · 프로젝트 위젯 ⌄ · … · ▶ ✓ ■ · ⚙) · 왼쪽 도구 창 줄 (프로젝트 · 실행) · 프로젝트 도구 창 · 탭 · 줄 번호 + 코드 칸 · 실행 창 · 상태 줄
 *   프로젝트가 없으면 시작 창 (최근 프로젝트 · 새 프로젝트 · 열기) */
#define TBH (HIDEP[JDH_PANE_TOOLBAR] ? 0 : SC(40))
#define SBH (HIDEP[JDH_PANE_STATUS] ? 0 : SC(26))
#define STW (HIDEP[JDH_PANE_STRIP] ? 0 : SC(40))
#define TABH (HIDEP[JDH_PANE_TABS] ? 0 : SC(36))
#define GUTW (HIDEP[JDH_PANE_GUTTER] ? 0 : SC(52 * (ZOOM > 100 ? ZOOM : 100) / 100))
#define PHEAD SC(32)
#define PWID ((EXPL || PANON >= 0 || BELOWSHOW) && !HIDEP[JDH_PANE_PROJECT] ? SC(260) : 0)
#define RSTW (NPLS && !HIDEP[JDH_PANE_RIGHT] ? SC(34) : 0)   /* 오른쪽 도구 창 줄 (사이드바가 하나라도 있을 때만) */
#define SMAX (SIDEMAX && SIDEON >= 0 && RSTW)
static int sideMaxOn(void) { return SMAX; }
#define SFULL (SIDEMAX == 2 && SMAX)   /* 0.9.6b: sideMax(side, 2) = 프로젝트 창 · 디버그 로그까지 덮음 (ModelList) */
static int sideW(int W) { if (!RSTW || SIDEON < 0) return 0; if (SIDEMAX == 2) return W - STW - RSTW; if (SIDEMAX) return W - STW - PWID - RSTW; int s = SC(SIDEW), mx = W - STW - PWID - RSTW - SC(240); if (s > mx) s = mx; if (s < SC(160)) s = SC(160); return s; }
static int logH(int H) { if (!LOGV) return 0; int lh = SC(LOGH); int mx = H - TBH - SBH - TABH - PHEAD - SC(80); if (lh > mx) lh = mx; if (lh < SC(60)) lh = SC(60); return lh; }
static int runTop(int H) { return LOGV ? H - SBH - logH(H) - PHEAD : H - SBH; }
static void editMargins(void) { RECT r; GetClientRect(hEdit, &r); r.left += SC(8); r.top += SC(4); SendMessageW(hEdit, EM_SETRECT, 0, (LPARAM)&r); RECT q; GetClientRect(hLog, &q); q.left += SC(10); q.top += SC(4); SendMessageW(hLog, EM_SETRECT, 0, (LPARAM)&q); }
/* ----- 최근 프로젝트 (%APPDATA%\JDH\dev-recent.txt · 12개) ----- */
static wchar_t RECENT[12][MAX_PATH]; static int NRECENT;
static void recentLoad(void) {
    NRECENT = 0; wchar_t p[MAX_PATH]; if (!appPath(L"dev-recent.txt", p)) return;
    DWORD n; char *b = readFileA(p, &n); if (!b) return;
    for (char *ln = strtok(b, "\r\n"); ln && NRECENT < 12; ln = strtok(NULL, "\r\n")) { if (!*ln) continue; MultiByteToWideChar(CP_UTF8, 0, ln, -1, RECENT[NRECENT], MAX_PATH); if (dirExists(RECENT[NRECENT])) NRECENT++; }
    free(b);
}
static void recentSave(void) {
    wchar_t p[MAX_PATH]; if (!appPath(L"dev-recent.txt", p)) return;
    wchar_t *t = calloc(12 * (MAX_PATH + 2) + 1, sizeof(wchar_t)); for (int i = 0; i < NRECENT; i++) { wcscat(t, RECENT[i]); wcscat(t, L"\r\n"); }
    DWORD n; char *b = wideToUtf8(t, &n); writeFileA(p, b, n); free(b); free(t);
}
static void recentAdd(const wchar_t *dir) {
    recentLoad(); int k = 0; for (; k < NRECENT; k++) if (!_wcsicmp(RECENT[k], dir)) break;
    if (k == NRECENT && NRECENT < 12) NRECENT++; if (k >= NRECENT) k = NRECENT - 1;
    for (int i = k; i > 0; i--) wcscpy(RECENT[i], RECENT[i - 1]); wcsncpy(RECENT[0], dir, MAX_PATH - 1); recentSave();
}
static void recentForget(int k) { if (k < 0 || k >= NRECENT) return; for (int i = k; i < NRECENT - 1; i++) wcscpy(RECENT[i], RECENT[i + 1]); NRECENT--; recentSave(); }
/* ----- 시작 창 (IntelliJ Welcome) ----- */
static int WHOVER = -1;
#define WSIDE SC(230)
static int WTAB;   /* 시작 창 왼쪽 탭: 0 프로젝트 · 1 서버 (server.bat · server.sh 가 있는 폴더) */
static int isSrvDir(const wchar_t *d) { wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\server.bat", d); p[MAX_PATH - 1] = 0; if (fileExists(p)) return 1; _snwprintf(p, MAX_PATH, L"%ls\\server.sh", d); p[MAX_PATH - 1] = 0; return fileExists(p); }
static int welVis(int *vis) { int n = 0; for (int i = 0; i < NRECENT; i++) if (isSrvDir(RECENT[i]) == (WTAB == 1)) vis[n++] = i; return n; }
static int WHBTN = -1, WDRAG = -1;   /* 마우스가 올라간 줄 단추 (0 ⠿ · 1 …) · 끌고 있는 줄 (보이는 순서) */
static int welBtnX(int x0, int rw, int b) { return x0 + rw - SC(64) + b * SC(34); }
static int welBtnAt(int W, int x, int y) {   /* 그 점이 어느 줄 단추인지 (-1 = 아님) */
    int x0 = WSIDE + SC(24), rw = W - x0 - SC(24), top = SC(76); if (y < top) return -1; int yy = (y - top) % SC(56);
    if (yy < SC(12) || yy >= SC(40)) return -1; for (int b = 0; b < 2; b++) { int bx = welBtnX(x0, rw, b); if (x >= bx && x < bx + SC(28)) return b; } return -1; }
static int welRow(int y) { int top = SC(76); if (y < top) return -1; int vis[12], nv = welVis(vis), k = (y - top) / SC(56); return k < nv ? vis[k] : -1; }
/* 왼쪽 아래 줄 (아래에서 위로): Snacks Found. (링크) · ⚙ 설정 · ♪ 지금 재생 */
#define WEL_SNACK_Y(H) ((H) - SC(30))
#define WEL_SET_Y(H) ((H) - SC(66))
#define WEL_PLAY_Y(H) ((H) - SC(100))
static void showWelcome(int on);
static void welRename(int k) {   /* 프로젝트 폴더 이름 바꾸기 (닫힌 프로젝트만) · 목록 경로도 바꿈 */
    if (PROJ[0] && !_wcsicmp(PROJ, RECENT[k])) { msgf(MB_ICONWARNING, L"%ls", T(S_PREN_OPEN)); return; }
    wchar_t old[MAX_PATH], name[MAX_PATH] = L"", cur[MAX_PATH]; wcscpy(old, RECENT[k]); wcsncpy(cur, baseName(old), MAX_PATH - 1); cur[MAX_PATH - 1] = 0;
    if (!inputBox(T(S_PRENAME), cur, name) || !name[0] || !wcscmp(name, baseName(old))) return;
    if (wcspbrk(name, L"\\/:*?\"<>|") || !wcscmp(name, L".") || !wcscmp(name, L"..")) { msgf(MB_ICONERROR, T(S_BADNAME), name); return; }
    wchar_t nw[MAX_PATH]; wcscpy(nw, old); wchar_t *sl = wcsrchr(nw, L'\\'); if (!sl) return; sl[1] = 0;
    if (wcslen(nw) + wcslen(name) >= MAX_PATH) return; wcscat(nw, name);
    if (!MoveFileW(old, nw)) { msgf(MB_ICONERROR, T(S_PREN_FAIL), name); return; }
    wcscpy(RECENT[k], nw); recentSave(); InvalidateRect(hWel, NULL, FALSE);
}
static void welMore(HWND h, int k) {   /* … 단추 메뉴: 이름 변경 · 에디터에서 지우기 */
    HMENU m = menuNew(); menuAdd(m, ID_C_PRENAME, L"\x270E", T(S_PRENAME), NULL, 0); menuAdd(m, ID_C_FORGET, L"\x2715", T(S_RM_EDITOR), NULL, 0); POINT pt; GetCursorPos(&pt);
    int r2 = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTBUTTON, pt.x, pt.y, 0, hMain, NULL); DestroyMenu(m);
    if (r2 == ID_C_FORGET) { recentForget(k); WHOVER = -1; InvalidateRect(h, NULL, FALSE); } else if (r2 == ID_C_PRENAME) welRename(k);
}
static LRESULT CALLBACK WelProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC wdc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); int W = r.right, H = r.bottom;
        HDC dc = CreateCompatibleDC(wdc); HBITMAP bm = CreateCompatibleBitmap(wdc, W, H); HGDIOBJ ob = SelectObject(dc, bm);
        fillRect(dc, 0, 0, WSIDE, H, TH.panel); fillRect(dc, WSIDE, 0, W - WSIDE, H, TH.bg); fillRect(dc, WSIDE, 0, 1, H, TH.line);
        /* 왼쪽: 로고 · 이름 · 버전 · 「프로젝트」 */
        { int cx = SC(20) + SC(16), cy = SC(36), rr = SC(14); HPEN p1 = CreatePen(PS_SOLID, SC(3), TH.deep); HGDIOBJ op = SelectObject(dc, p1), obr = SelectObject(dc, GetStockObject(NULL_BRUSH));
          Ellipse(dc, cx - rr, cy - rr, cx + rr, cy + rr); SelectObject(dc, op); DeleteObject(p1);
          HPEN p2 = CreatePen(PS_SOLID, SC(2), TH.accent); op = SelectObject(dc, p2); Arc(dc, cx - rr, cy - rr, cx + rr, cy + rr, cx + rr, cy - rr / 2, cx, cy - rr); SelectObject(dc, op); SelectObject(dc, obr); DeleteObject(p2); }
        textAt(dc, hFontBold, TH.text, SC(64), SC(20), WSIDE, SC(18), L"JawBreaker Dev.", DT_LEFT | DT_SINGLELINE);
        wchar_t v[48]; _snwprintf(v, 48, L"1.7 · JDH %ls", JDH_VER_W); v[47] = 0; textAt(dc, hFontSmall, TH.dim, SC(64), SC(40), WSIDE, SC(16), v, DT_LEFT | DT_SINGLELINE);
        for (int k = 0; k < 2; k++) {   /* 탭: 프로젝트 · 서버 */
            int ty = SC(80) + k * SC(34); if (WTAB == k) roundRect(dc, SC(10), ty, WSIDE - SC(20), SC(30), SC(6), TH.accent2, TH.accent2);
            textAt(dc, hFontUI, WTAB == k ? TH.text : TH.dim, SC(22), ty, WSIDE, SC(30), T(k ? S_SERVERS : S_PROJECTS), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
        if (AMBOPEN && AMBPATH[0]) {   /* ♪ 지금 재생 (누르면 멈춤 · 다시) */
            wchar_t nm[MAX_PATH]; ambTitle(nm, MAX_PATH);
            textAt(dc, hFontUI, AMBPLAYING ? TH.text : TH.dim, SC(14), WEL_PLAY_Y(H), SC(28), SC(28), AMBPLAYING ? L"♪" : L"❚❚", DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            textAt(dc, hFontSmall, AMBPLAYING ? TH.text : TH.dim, SC(44), WEL_PLAY_Y(H), WSIDE - SC(54), SC(28), nm, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        textAt(dc, hFontIcon, TH.dim, SC(14), WEL_SET_Y(H), SC(28), SC(28), L"⚙", DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        textAt(dc, hFontUI, TH.dim, SC(44), WEL_SET_Y(H), WSIDE, SC(28), T(S_SET_TITLE), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        textAt(dc, hFontSmall, mix(TH.dim, TH.accent, 110), SC(44), WEL_SNACK_Y(H), WSIDE - SC(54), SC(22), L"Snacks Found.", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        /* 오른쪽: 최근 프로젝트 (서버 탭 = 서버 프로젝트만) */
        int x0 = WSIDE + SC(24), top = SC(76), rw = W - x0 - SC(24), vis[12], nv = welVis(vis);
        if (!nv) textAt(dc, hFontUI, TH.dim, x0, top + SC(8), rw, SC(22), T(WTAB ? S_SRV_NONE : S_RECENT_NONE), DT_LEFT | DT_SINGLELINE);
        for (int k = 0; k < nv; k++) {
            int i = vis[k], y = top + k * SC(56);
            if (i == WHOVER) roundRect(dc, x0 - SC(8), y, rw + SC(16), SC(52), SC(6), TH.accent2, TH.accent2);
            const wchar_t *nm = baseName(RECENT[i]); wchar_t ini[3] = {(wchar_t)towupper(nm[0]), nm[0] && nm[1] ? (wchar_t)towupper(nm[1]) : 0, 0};
            if (!projIconDraw(dc, RECENT[i], x0, y + SC(10), SC(32))) {   /* 프로젝트 아이콘 (icon.png) · 없으면 머리글자 */
                roundRect(dc, x0, y + SC(10), SC(32), SC(32), SC(6), TH.deep, TH.deep);
                textAt(dc, hFontBold, TH.text, x0, y + SC(10), SC(32), SC(32), ini, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
            textAt(dc, hFontBold, TH.text, x0 + SC(44), y + SC(8), rw - SC(52) - SC(72), SC(20), nm, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
            textAt(dc, hFontSmall, TH.dim, x0 + SC(44), y + SC(28), rw - SC(52) - SC(72), SC(18), RECENT[i], DT_LEFT | DT_SINGLELINE | DT_PATH_ELLIPSIS);
            /* 오른쪽: ⠿ 끌어서 옮기기 · … 메뉴 (이름 변경 · 에디터에서 지우기) */
            for (int b = 0; b < 2; b++) { int bx = welBtnX(x0, rw, b), by = y + SC(12); int on = i == WHOVER && WHBTN == b;
                if (on || (WDRAG >= 0 && b == 0 && k == WDRAG)) roundRect(dc, bx, by, SC(28), SC(28), SC(6), TH.deep, TH.deep);
                COLORREF fc = i == WHOVER || k == WDRAG ? TH.text : TH.dim; int cx = bx + SC(14), cy = by + SC(14), d = SC(3) > 2 ? SC(3) : 2;   /* 글자 대신 직접 그림 — 글꼴 밑줄 위치와 상관없이 단추 한가운데 */
                if (b) for (int q = -1; q <= 1; q++) fillRect(dc, cx + q * SC(6) - d / 2, cy - d / 2, d, d, fc);   /* … 점 셋 (가로 · 가운데) */
                else for (int q = -1; q <= 1; q++) fillRect(dc, cx - SC(6), cy + q * SC(4) - (SC(2) > 1 ? SC(2) : 1) / 2, SC(12), SC(2) > 1 ? SC(2) : 1, fc); }   /* ≡ 줄 셋 */
        }
        BitBlt(wdc, 0, 0, W, H, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc);
        EndPaint(h, &ps); return 0;
    }
    case WM_SIZE: { RECT r; GetClientRect(h, &r); MoveWindow(hBtn[B_WOPEN], r.right - SC(24) - SC(96), SC(24), SC(96), SC(30), TRUE); MoveWindow(hBtn[B_WNEW], r.right - SC(24) - SC(96) * 2 - SC(8) - SC(40), SC(24), SC(136), SC(30), TRUE); return 0; }
    case WM_MOUSEMOVE: { RECT cr; GetClientRect(h, &cr);
        if (WDRAG >= 0) {   /* 끌기: 마우스가 있는 자리로 줄을 옮김 (보이는 목록 안 · RECENT 순서를 바꿈) */
            int vis[12], nv = welVis(vis), t = (GET_Y_LPARAM(lp) - SC(76)) / SC(56); if (GET_Y_LPARAM(lp) < SC(76)) t = 0; if (t > nv - 1) t = nv - 1;
            if (t >= 0 && t != WDRAG) { int a = vis[WDRAG], b = vis[t]; wchar_t tmp[MAX_PATH]; wcscpy(tmp, RECENT[a]);
                if (a < b) for (int i = a; i < b; i++) wcscpy(RECENT[i], RECENT[i + 1]); else for (int i = a; i > b; i--) wcscpy(RECENT[i], RECENT[i - 1]);
                wcscpy(RECENT[b], tmp); WDRAG = t; WHOVER = b; InvalidateRect(h, NULL, FALSE); }
            return 0; }
        int k = GET_X_LPARAM(lp) > WSIDE ? welRow(GET_Y_LPARAM(lp)) : -1, bt = k >= 0 ? welBtnAt(cr.right, GET_X_LPARAM(lp), GET_Y_LPARAM(lp)) : -1;
        if (k != WHOVER || bt != WHBTN) { WHOVER = k; WHBTN = bt; InvalidateRect(h, NULL, FALSE); }
        SetCursor(LoadCursorW(NULL, bt == 0 ? IDC_SIZENS : IDC_ARROW));
        TRACKMOUSEEVENT te = {sizeof te, TME_LEAVE, h, 0}; TrackMouseEvent(&te); return 0; }
    case WM_MOUSELEAVE: if (WHOVER >= 0 && WDRAG < 0) { WHOVER = -1; WHBTN = -1; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_LBUTTONDOWN: { RECT cr; GetClientRect(h, &cr); int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        if (x > WSIDE && welRow(y) >= 0 && welBtnAt(cr.right, x, y) == 0) { WDRAG = (y - SC(76)) / SC(56); SetCapture(h); SetCursor(LoadCursorW(NULL, IDC_SIZENS)); InvalidateRect(h, NULL, FALSE); }
        return 0; }
    case WM_CAPTURECHANGED: if (WDRAG >= 0) { WDRAG = -1; recentSave(); InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_LBUTTONUP: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp); RECT r; GetClientRect(h, &r);
        if (x < WSIDE) {
            for (int k = 0; k < 2; k++) if (y >= SC(80) + k * SC(34) && y < SC(110) + k * SC(34)) { if (WTAB != k) { WTAB = k; WHOVER = -1; InvalidateRect(h, NULL, FALSE); } return 0; }
            if (y >= WEL_SNACK_Y(r.bottom) && y < WEL_SNACK_Y(r.bottom) + SC(22)) { ShellExecuteW(hMain, L"open", SNACKS_URL, NULL, NULL, SW_SHOWNORMAL); return 0; }
            if (y >= WEL_SET_Y(r.bottom) && y < WEL_SET_Y(r.bottom) + SC(28)) { SendMessageW(hMain, WM_COMMAND, ID_C_SETTINGS, 0); return 0; }
            if (AMBOPEN && y >= WEL_PLAY_Y(r.bottom) && y < WEL_PLAY_Y(r.bottom) + SC(28)) { ambPauseToggle(); return 0; }
            return 0;
        }
        if (WDRAG >= 0) { ReleaseCapture(); return 0; }   /* 끌기 끝 (WM_CAPTURECHANGED 가 저장) */
        int k = x > WSIDE ? welRow(y) : -1; if (k < 0) return 0;
        int bt = welBtnAt(r.right, x, y); if (bt == 0) return 0;
        if (bt == 1) { welMore(h, k); return 0; }
        { wchar_t d[MAX_PATH]; wcscpy(d, RECENT[k]); SendMessageW(hMain, WM_COMMAND, ID_R_FIRST + k, 0); }
        return 0;
    }
    case WM_RBUTTONUP: { int k = GET_X_LPARAM(lp) > WSIDE ? welRow(GET_Y_LPARAM(lp)) : -1; if (k < 0) return 0;
        HMENU m = menuNew(); menuAdd(m, ID_C_PICON, L"◆", T(S_PICON), NULL, 0); menuAdd(m, ID_C_FORGET, L"✕", T(S_FORGET), NULL, 0); POINT pt; GetCursorPos(&pt);
        int r2 = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hMain, NULL);
        if (r2 == ID_C_FORGET) { recentForget(k); InvalidateRect(h, NULL, FALSE); } else if (r2 == ID_C_PICON) { wchar_t d[MAX_PATH]; wcscpy(d, RECENT[k]); cmdProjIcon(d); }
        DestroyMenu(m); return 0; }
    case WM_COMMAND: SendMessageW(hMain, WM_COMMAND, wp, lp); return 0;
    case WM_DRAWITEM: drawBtn((DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static void layout(void);
static BOOL CALLBACK kidShow(HWND k, LPARAM on) { if (GetParent(k) == hMain && k != hWel && k != hAc && (GetWindowLongPtrW(k, GWL_STYLE) & WS_CHILD)) ShowWindow(k, on ? SW_SHOW : SW_HIDE); return TRUE; }
static void showWelcome(int on) {   /* 시작 창이 보이는 동안 편집기 쪽 컨트롤은 숨김 */
    recentLoad(); WHOVER = -1;
    if (on) { EnumChildWindows(hMain, kidShow, 0); RECT r; GetClientRect(hMain, &r); MoveWindow(hWel, 0, 0, r.right, r.bottom, TRUE); ShowWindow(hWel, SW_SHOW); InvalidateRect(hWel, NULL, TRUE); }
    else { ShowWindow(hWel, SW_HIDE); EnumChildWindows(hMain, kidShow, 1); layout(); }
}
static void layout(void) {
    belowSync();   /* */
    RECT r; GetClientRect(hMain, &r); int W = r.right, H = r.bottom, lh = logH(H), pw = PWID, rt = runTop(H);
    if (hWel && IsWindowVisible(hWel)) { MoveWindow(hWel, 0, 0, W, H, TRUE); return; }
    int by = (SC(40) - SC(30)) / 2;
    { int tb = !HIDEP[JDH_PANE_TOOLBAR]; const int tbb[11] = {B_MFILE, B_MEDIT, B_MVIEW, B_MSET, B_PROJ, B_SET, B_STOP, B_CHECK, B_RUN, B_DEBUG, B_SHELL};   /* API 2: 도구 막대 숨김 */
      for (int i = 0; i < 11; i++) ShowWindow(hBtn[tbb[i]], tb && !(SOLO && i >= 4 && tbb[i] != B_SET) ? SW_SHOW : SW_HIDE); for (int i = 0; i < NPLB; i++) ShowWindow(PLB[i].h, tb && !SOLO ? SW_SHOW : SW_HIDE); }   /* SOLO: 프로젝트 · 실행 · 검사 · 셸 단추 없음 */
    ShowWindow(hBtn[B_MENU], SW_HIDE);   /* 예전 ☰ → 메뉴 막대 (파일 · 편집 · 보기 · 설정 · 0.9.6) */
    int mx = SC(6);
    { HDC dc = GetDC(hMain); for (int i = B_MFILE; i <= B_MSET; i++) { wchar_t t[64]; GetWindowTextW(hBtn[i], t, 64); int mw = textW(dc, hFontUI, t) + SC(20); MoveWindow(hBtn[i], mx, by, mw, SC(30), TRUE); mx += mw + SC(2); } ReleaseDC(hMain, dc); }
    { HDC dc = GetDC(hMain); wchar_t t[128]; GetWindowTextW(hBtn[B_PROJ], t, 128); int pw2 = SC(20) + SC(14) + textW(dc, hFontBold, t) + SC(30); ReleaseDC(hMain, dc); if (pw2 > SC(320)) pw2 = SC(320);
      MoveWindow(hBtn[B_PROJ], mx + SC(10), by, pw2, SC(30), TRUE); }
    int bx = W - SC(8);
    const int ord[4] = {B_SET, B_STOP, B_CHECK, B_RUN};
    for (int i = 0; i < 4; i++) { bx -= SC(32); MoveWindow(hBtn[ord[i]], bx, by, SC(32), SC(30), TRUE); bx -= i == 0 ? SC(14) : SC(2); }
    bx -= SC(32); MoveWindow(hBtn[B_DEBUG], bx, by, SC(32), SC(30), TRUE); bx -= SC(2);   /* ▶ 왼쪽: 🐞 디버그 */
    { HDC dc = GetDC(hMain); wchar_t t[64]; GetWindowTextW(hBtn[B_SHELL], t, 64); int sw = textW(dc, hFontBold, t) + SC(22); ReleaseDC(hMain, dc);   /* 그 왼쪽: 셸 열기 */
      bx -= SC(6) + sw; MoveWindow(hBtn[B_SHELL], bx, by, sw, SC(30), TRUE); }
    for (int i = 0; i < NPLB; i++) { bx -= SC(4) + SC(32); MoveWindow(PLB[i].h, bx, by, SC(32), SC(30), TRUE); }   /* 플러그인 단추 (API 2) */
    int ex0 = EXPL && !HIDEP[JDH_PANE_PROJECT] && !SFULL && !SOLO;
    ShowWindow(hTree, ex0 ? SW_SHOW : SW_HIDE);
    { const int pb[5] = {B_MOREB, B_DELB, B_RENAMEB, B_ADDDIR, B_ADDFILE}; for (int i = 0; i < 5; i++) ShowWindow(hBtn[pb[i]], ex0 ? SW_SHOW : SW_HIDE); }
    int pbot = rt;   /* 프로젝트 창은 실행 창 위까지 */
    if (ex0) {
        { const int pb[5] = {B_MOREB, B_DELB, B_RENAMEB, B_ADDDIR, B_ADDFILE};   /* 오른쪽부터: ⋯ · 🗑 · ✎ · 🗀 · + (웹 판 탐색기 단추 줄) */
          int x = STW + pw - SC(6); for (int i = 0; i < 5; i++) { x -= SC(28); MoveWindow(hBtn[pb[i]], x, TBH + SC(4), SC(28), SC(28), TRUE); x -= i == 0 || i == 2 ? SC(6) : SC(2); } }
        MoveWindow(hTree, STW, TBH + SC(36), pw - 1, pbot - TBH - SC(36), TRUE);
    }
    { int bs = BELOWSHOW && BELOWON >= 0 && !HIDEP[JDH_PANE_PROJECT] && !SFULL;   /* 폴더 아이콘 아래 창 = 프로젝트 자리 전체 */
      for (int k = 0; k < NPLW; k++) { int on = bs && BELOWON == k; ShowWindow(PLW[k].h, on ? SW_SHOW : SW_HIDE); if (on) MoveWindow(PLW[k].h, STW, TBH + SC(36), pw - 1, pbot - TBH - SC(36), TRUE); } }
    for (int k = 0; k < NPLP; k++) { int on = PANON == k && !HIDEP[JDH_PANE_PROJECT] && !SFULL; ShowWindow(PLP[k].h, on ? SW_SHOW : SW_HIDE); if (on) MoveWindow(PLP[k].h, STW, TBH + SC(36), pw - 1, pbot - TBH - SC(36), TRUE); }   /* 플러그인 도구 창 */
    int ex = STW + pw, sw = sideW(W), rsx = W - RSTW, ER = rsx - sw;   /* ER = 편집기 오른쪽 끝 (사이드바 · 오른쪽 줄 왼쪽) */
    for (int k = 0; k < NPLS; k++) { int on = SIDEON == k && sw; ShowWindow(PLS[k].h, on ? SW_SHOW : SW_HIDE); if (on) MoveWindow(PLS[k].h, ER + 1, TBH + SC(36), sw - 1, (SFULL ? H - SBH : rt) - TBH - SC(36), TRUE); }
    ShowWindow(hTabs, TABH && !SMAX ? SW_SHOW : SW_HIDE); MoveWindow(hTabs, ex, TBH, ER > ex ? ER - ex : 1, TABH, TRUE);
    int ey = TBH + TABH, eh = rt - ey;
    MoveWindow(hGut, ex, ey, GUTW, eh, TRUE);
    MoveWindow(hEdit, ex + GUTW, ey, ER - ex - GUTW, eh, TRUE);
    MoveWindow(hView, ex, ey, ER - ex, eh, TRUE);
    for (int k = 0; k < NPLV; k++) MoveWindow(PLV[k].h, ex, ey, ER - ex, eh, TRUE);   /* 코드 화면 교체 (API 2) */
    viewSync();
    ShowWindow(hLog, LOGV && !SFULL ? SW_SHOW : SW_HIDE); ShowWindow(hBtn[B_CLEAR], LOGV && !SFULL ? SW_SHOW : SW_HIDE); ShowWindow(hBtn[B_HIDE], LOGV && !SFULL ? SW_SHOW : SW_HIDE); dbgButtons();
    if (LOGV && !SFULL) {
        MoveWindow(hBtn[B_HIDE], rsx - SC(8) - SC(28), rt + SC(2), SC(28), SC(28), TRUE);
        MoveWindow(hBtn[B_CLEAR], rsx - SC(8) - SC(28) - SC(30), rt + SC(2), SC(28), SC(28), TRUE);
        { int dx = rsx - SC(8) - SC(28) - SC(30) - SC(12);   /* 디버거로 멈췄을 때: 계속 · 다음 줄 · 들어가기 · 나가기 */
          for (int b = B_DOUT; b >= B_DCONT; b--) { HDC dc = GetDC(hMain); wchar_t t[64]; GetWindowTextW(hBtn[b], t, 64); int bw = textW(dc, hFontBold, t) + SC(18); ReleaseDC(hMain, dc); dx -= bw + SC(4); MoveWindow(hBtn[b], dx, rt + SC(2), bw, SC(28), TRUE); } }
        MoveWindow(hLog, STW, H - SBH - lh, rsx - STW, lh, TRUE);   /* (STW · SBH 는 API 2 hide 로 0 일 수 있음) */
    }
    ShowWindow(hPath, SBH ? SW_SHOW : SW_HIDE); MoveWindow(hPath, 0, H - SBH, W, SBH, TRUE);
    editMargins();
    InvalidateRect(hMain, NULL, FALSE);
}
/* 왼쪽 도구 창 줄의 아이콘 자리 */
static RECT stripeIcon(int which, int H) { RECT r; r.left = SC(4); r.right = STW - SC(4); if (which == 0) { r.top = TBH + SC(6); } else if (which == 1) { r.top = H - SBH - SC(38); } else { r.top = TBH + SC(6) + (which - 1) * SC(36); } r.bottom = r.top + SC(32); return r; }   /* 0 = 프로젝트 · 1 = 실행 창 · 2 + k = 플러그인 도구 창 k */
static RECT sideIcon(int k, int W) { RECT r; r.left = W - RSTW + SC(4); r.right = W - SC(4); r.top = TBH + SC(6) + k * SC(34); r.bottom = r.top + SC(30); return r; }   /* 오른쪽 줄의 사이드바 아이콘 k */
static RECT sideFold(int W) { RECT r; r.right = W - RSTW - SC(6); r.left = r.right - SC(28); r.top = TBH + SC(4); r.bottom = r.top + SC(28); return r; }   /* 사이드바 머리의 접기 단추 */
static RECT sideMaxR(int W) { RECT r = sideFold(W); r.right = r.left - SC(2); r.left = r.right - SC(28); return r; }   /* 그 왼쪽: 전체화면 / 되돌리기 */
static void plPaint(HDC dc, const RECT *r);
static void paintMain0(HDC dc);
/* 그림 아이콘 — 플러그인 아이콘이 "@이름" 이면 글자 대신 그림 (지금: @git = 주황 마름모 + 가지) · 모르는 이름 = 0 */
static int vecIcon(HDC dc, const wchar_t *ic, RECT r, int on) {
    if (!ic || wcscmp(ic, L"@git")) return 0;
    int w = r.right - r.left, h = r.bottom - r.top, sz = (w < h ? w : h) * 78 / 100, cx = r.left + w / 2, cy = r.top + h / 2, hs = sz / 2;
    COLORREF c = on ? RGB(240, 80, 50) : mix(TH.dim, RGB(240, 80, 50), 150), wc = on ? RGB(255, 255, 255) : TH.panel;
    POINT d[4] = { {cx, cy - hs}, {cx + hs, cy}, {cx, cy + hs}, {cx - hs, cy} };
    HBRUSH b = CreateSolidBrush(c); HPEN pn = CreatePen(PS_SOLID, 1, c); HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pn);
    Polygon(dc, d, 4);
    int t = sz / 9 < 2 ? 2 : sz / 9, dr = sz / 11 < 2 ? 2 : sz / 11;
    int ax = cx - sz * 12 / 100, ay = cy - sz * 20 / 100, bx = ax, by = cy + sz * 22 / 100, kx = cx + sz * 17 / 100, ky = cy - sz * 2 / 100;
    HPEN lp = CreatePen(PS_SOLID, t, wc); HBRUSH wb = CreateSolidBrush(wc); SelectObject(dc, lp); SelectObject(dc, wb);
    MoveToEx(dc, ax, ay - sz * 14 / 100, NULL); LineTo(dc, bx, by); MoveToEx(dc, ax, ay, NULL); LineTo(dc, kx, ky);
    SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, bx - dr, by - dr, bx + dr + 1, by + dr + 1); Ellipse(dc, kx - dr, ky - dr, kx + dr + 1, ky + dr + 1); Ellipse(dc, ax - dr, ay - dr, ax + dr + 1, ay + dr + 1);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(pn); DeleteObject(lp); DeleteObject(wb);
    return 1;
}
static void paintMain(HDC dc) { paintMain0(dc); RECT r; GetClientRect(hMain, &r); plPaint(dc, &r); }
static void paintMain0(HDC dc) {
    RECT r; GetClientRect(hMain, &r); int W = r.right, H = r.bottom, pw = PWID, rt = runTop(H);
    /* 도구 막대 */
    fillRect(dc, 0, 0, W, TBH, TH.panel); fillRect(dc, 0, TBH - 1, W, 1, TH.line);
    if (SAFE && TBH) { int bw = textW(dc, hFontBold, T(S_SAFE_BADGE)) + SC(24), bh = SC(24); roundRect(dc, (W - bw) / 2, (TBH - bh) / 2, bw, bh, SC(6), RGB(0xc0, 0x30, 0x30), RGB(0xc0, 0x30, 0x30));
        textAt(dc, hFontBold, RGB(255, 255, 255), (W - bw) / 2, (TBH - bh) / 2, bw, bh, T(S_SAFE_BADGE), DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
    /* 도구 창 줄 */
    fillRect(dc, 0, TBH, STW, H - TBH - SBH, TH.panel); fillRect(dc, STW - 1, TBH, 1, H - TBH - SBH, TH.line);
    if (STW) for (int k = 0; k < 2; k++) { RECT ic = stripeIcon(k, H); int on = k == 0 ? EXPL : LOGV;
        if (on) roundRect(dc, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, SC(6), TH.accent2, TH.accent2);
        textAt(dc, k == 0 ? hFontEmoji : hFontIcon, on ? TH.text : TH.dim, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, k == 0 ? L"🗀" : L"▶", DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
    if (STW) for (int k = 0; k < NPLP; k++) { RECT ic = stripeIcon(2 + k, H); int on = PANON == k;   /* 플러그인 도구 창 */
        if (on) roundRect(dc, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, SC(6), TH.accent2, TH.accent2);
        if (!vecIcon(dc, PLP[k].icon, ic, on)) textAt(dc, hFontEmoji, on ? TH.text : TH.dim, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, PLP[k].icon, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
    if (STW && belowVis()) { RECT ic = stripeIcon(2 + NPLP, H); int on = BELOWSHOW;   /* 폴더 아래 창 아이콘 (Emulator 탭을 볼 때만) */
        if (on) roundRect(dc, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, SC(6), TH.accent2, TH.accent2);
        textAt(dc, hFontIcon, on ? TH.text : TH.dim, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, PLW[BELOWON].icon[0] ? PLW[BELOWON].icon : L"◇", DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
    /* 프로젝트 도구 창 머리 */
    if (!pw) {}
    else if (EXPL) {
        fillRect(dc, STW, TBH, pw, rt - TBH, TH.panel); fillRect(dc, STW + pw - 1, TBH, 1, rt - TBH, TH.line);
        textAt(dc, hFontBold, TH.text, STW + SC(12), TBH, pw, SC(36), T(S_PROJECT), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    } else if (BELOWSHOW && BELOWON >= 0) {   /* 폴더 아래 창 머리 */
        fillRect(dc, STW, TBH, pw, rt - TBH, TH.panel); fillRect(dc, STW + pw - 1, TBH, 1, rt - TBH, TH.line);
        textAt(dc, hFontBold, TH.text, STW + SC(12), TBH, pw, SC(36), PLW[BELOWON].title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    } else if (PANON >= 0) {   /* 플러그인 도구 창 머리 */
        fillRect(dc, STW, TBH, pw, rt - TBH, TH.panel); fillRect(dc, STW + pw - 1, TBH, 1, rt - TBH, TH.line);
        textAt(dc, hFontBold, TH.text, STW + SC(12), TBH, pw, SC(36), PLP[PANON].title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    /* 오른쪽 도구 창 줄 · 사이드바 머리 */
    if (RSTW) {
        int rsx = W - RSTW, sw = sideW(W);
        fillRect(dc, rsx, TBH, RSTW, H - TBH - SBH, TH.panel); fillRect(dc, rsx, TBH, 1, H - TBH - SBH, TH.line);
        for (int k = 0; k < NPLS; k++) { RECT ic = sideIcon(k, W); int on = SIDEON == k;
            if (on) roundRect(dc, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, SC(6), TH.accent2, TH.accent2);
            textAt(dc, hFontIcon, on ? TH.text : TH.dim, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, PLS[k].icon, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
        if (sw) { int x0 = rsx - sw, sb = rt;   /* 전체화면도 디버그 로그는 가리지 않음 */
            fillRect(dc, x0, TBH, sw, sb - TBH, TH.panel); fillRect(dc, x0, TBH, 1, sb - TBH, TH.line); fillRect(dc, x0, TBH + SC(36) - 1, sw, 1, TH.line);
            textAt(dc, hFontBold, TH.text, x0 + SC(12), TBH, sw - SC(78), SC(36), PLS[SIDEON].title, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            { RECT m = sideMaxR(W); int cx = (m.left + m.right) / 2, cy = (m.top + m.bottom) / 2, a = SC(5);   /* □ = 전체화면 · 겹친 □ = 되돌리기 (선으로 그림) */
              HPEN pn = CreatePen(PS_SOLID, SC(1) > 1 ? SC(1) : 1, TH.dim); HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
              if (SMAX) { Rectangle(dc, cx - a, cy - a + SC(3), cx + a - SC(3), cy + a + 1); MoveToEx(dc, cx - a + SC(3), cy - a + SC(3), NULL); LineTo(dc, cx - a + SC(3), cy - a); LineTo(dc, cx + a, cy - a); LineTo(dc, cx + a, cy + a - SC(3)); LineTo(dc, cx + a - SC(3), cy + a - SC(3)); }
              else Rectangle(dc, cx - a, cy - a, cx + a + 1, cy + a + 1);
              SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(pn); }
            RECT f = sideFold(W); textAt(dc, hFontIcon, TH.dim, f.left, f.top, f.right - f.left, f.bottom - f.top, L"\u2014", DT_CENTER | DT_VCENTER | DT_SINGLELINE); }   /* — = 접기 (IntelliJ 의 Hide 와 같은 자리) */
    }
    /* 실행 창 머리 */
    if (LOGV) {
        fillRect(dc, STW, rt, W - RSTW - STW, PHEAD, TH.panel); fillRect(dc, STW, rt, W - RSTW - STW, 1, TH.line);
        textAt(dc, hFontBold, TH.text, STW + SC(12), rt, W, PHEAD, T(S_LOG), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
}
static void editColors(void) {
    SendMessageW(hEdit, EM_SETBKGNDCOLOR, 0, TH.bg); SendMessageW(hLog, EM_SETBKGNDCOLOR, 0, TH.bg);
    CHARFORMAT2W cf; ZeroMemory(&cf, sizeof cf); cf.cbSize = sizeof cf; cf.dwMask = CFM_COLOR; cf.crTextColor = CR_CODE;
    SendMessageW(hEdit, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf); SendMessageW(hLog, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
    SendMessageW(hTree, TVM_SETBKCOLOR, 0, TH.panel); SendMessageW(hTree, TVM_SETTEXTCOLOR, 0, TH.text); SendMessageW(hTree, TVM_SETLINECOLOR, 0, TH.panel2);
}
static void applyTheme(void) {
    themeSet(themeNow()); editColors(); recolor();
    { wchar_t t[8]; _snwprintf(t, 8, L"%d", themeNow()); t[7] = 0; plFire(JDH_EV_THEME, t); }
    darkTitle(hMain); darkScroll(hEdit); darkScroll(hLog); darkScroll(hAc); darkScroll(hTree);
    RedrawWindow(hMain, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}
static void btnTexts(void) {
    SetWindowTextW(hBtn[B_SHELL], T(S_SHELL)); SetWindowTextW(hBtn[B_DEBUG], L"🐞"); SetWindowTextW(hBtn[B_DCONT], T(S_DCONT)); SetWindowTextW(hBtn[B_DOVER], T(S_DOVER)); SetWindowTextW(hBtn[B_DINTO], T(S_DINTO)); SetWindowTextW(hBtn[B_DOUT], T(S_DOUT)); SetWindowTextW(hBtn[B_RUN], L"▶"); SetWindowTextW(hBtn[B_STOP], L"■"); SetWindowTextW(hBtn[B_CHECK], L"✓"); SetWindowTextW(hBtn[B_MENU], L"☰"); SetWindowTextW(hBtn[B_SET], L"⚙");
    SetWindowTextW(hBtn[B_ADDFILE], L"+"); SetWindowTextW(hBtn[B_ADDDIR], L"🗀"); SetWindowTextW(hBtn[B_RENAMEB], L"✎"); SetWindowTextW(hBtn[B_DELB], L"🗑"); SetWindowTextW(hBtn[B_MOREB], L"⋯"); projTips(); SetWindowTextW(hBtn[B_CLEAR], L"⌫"); SetWindowTextW(hBtn[B_HIDE], L"—");
    SetWindowTextW(hBtn[B_PROJ], PROJ[0] ? baseName(PROJ) : T(S_TITLE_NONE));
    SetWindowTextW(hBtn[B_WNEW], T(S_NEWP)); SetWindowTextW(hBtn[B_WOPEN], T(S_OPENBTN));
    SetWindowTextW(hBtn[B_MFILE], T(S_MB_FILE)); SetWindowTextW(hBtn[B_MEDIT], T(S_MB_EDIT)); SetWindowTextW(hBtn[B_MVIEW], T(S_MB_VIEW)); SetWindowTextW(hBtn[B_MSET], T(S_MB_SET));
}
static void applyLang(void) {
    if (CFG.lang >= 0) LANG = CFG.lang;
    uiLangApply();
    btnTexts(); findDocs(); NACI = 0; acLoad(); treeReload(); setTitle(); layout();
    RedrawWindow(hMain, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
/* ================= 플러그인 (C 로 만든 DLL · %APPDATA%\JDH\plugins\*.dll) =================
 *   켜진 목록 = %APPDATA%\JDH\plugins.txt (한 줄에 DLL 이름) · 설정 창 「중요 설정」 에서 켬 · 다음에 열 때부터 불러옴
 *   격리 없음 (Dev. 와 같은 프로세스 · 권한) · Shift 를 누른 채 열거나 --no-plugins = 불러오지 않음 · 헤더 = sdk/jdh_plugin.h */
static int NOPLUG;   /* SAFE = --safe (jdh safe) — 플러그인 없이 · 빨간 「안전 모드」 · 설정에서 지우기 · 전부 초기화 */
typedef struct { wchar_t *menu, *keys; UINT vk; int mods; JdhCmdFn fn; void *ud; } PlCmd;
static PlCmd PLC[64]; static int NPLC;
typedef struct { JdhEvFn fn; void *ud; } PlEv;
static PlEv PLE[64]; static int NPLE;
static void plDir(wchar_t *o) { wchar_t a[MAX_PATH]; DWORD n = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH); o[0] = 0; if (!n || n >= MAX_PATH - 40) return; _snwprintf(o, MAX_PATH, L"%ls\\JDH\\plugins", a); o[MAX_PATH - 1] = 0; }
static int plTrash(const wchar_t *path) {   /* 휴지통으로 (파일 · 폴더) · 1 = 지움 */
    wchar_t from[MAX_PATH + 2]; ZeroMemory(from, sizeof from); wcsncpy(from, path, MAX_PATH - 1);   /* 끝에 NUL 두 개 */
    SHFILEOPSTRUCTW op; ZeroMemory(&op, sizeof op); op.wFunc = FO_DELETE; op.pFrom = from; op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    SHFileOperationW(&op); return GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES;
}
static void plRmPath(wchar_t *o) { wchar_t a[MAX_PATH]; DWORD n = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH); o[0] = 0; if (!n || n >= MAX_PATH - 40) return; _snwprintf(o, MAX_PATH, L"%ls\\JDH\\plugins-remove.txt", a); o[MAX_PATH - 1] = 0; }   /* 다시 열 때 지울 플러그인 */
static int plInList(const char *list, const wchar_t *name) {   /* 한 줄 = 이름 하나 */
    if (!list) return 0; char nm[200]; WideCharToMultiByte(CP_UTF8, 0, name, -1, nm, 200, NULL, NULL); size_t L = strlen(nm); if (!L) return 0;
    for (const char *q = list; (q = strstr(q, nm)); q += L) if ((q == list || q[-1] == '\n') && (q[L] == '\r' || q[L] == '\n' || !q[L])) return 1;
    return 0;
}
static void plPendSet(const wchar_t *name, int on) {   /* 지울 목록에 넣음 (1) · 뺌 (0) */
    wchar_t rp[MAX_PATH]; plRmPath(rp); if (!rp[0]) return;
    DWORD n = 0; char *b = readFileA(rp, &n), *o = calloc(1, (b ? n : 0) + 260); size_t L = 0; char nm[200]; WideCharToMultiByte(CP_UTF8, 0, name, -1, nm, 200, NULL, NULL);
    if (!o) { free(b); return; }
    for (char *ln = b, *nx; ln && *ln; ln = nx) { nx = strchr(ln, '\n'); if (nx) *nx++ = 0; size_t k = strlen(ln); while (k && (ln[k - 1] == '\r' || ln[k - 1] == ' ')) ln[--k] = 0; if (k && strcmp(ln, nm)) L += sprintf(o + L, "%s\n", ln); }
    if (on) L += sprintf(o + L, "%s\n", nm);
    free(b); if (L) writeFileA(rp, o, (DWORD)L); else DeleteFileW(rp); free(o);
}
static void plListPath(wchar_t *o) { wchar_t a[MAX_PATH]; DWORD n = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH); o[0] = 0; if (!n || n >= MAX_PATH - 40) return; _snwprintf(o, MAX_PATH, L"%ls\\JDH\\plugins.txt", a); o[MAX_PATH - 1] = 0; }
/* 위계: 부모 밑에 자식 (깊이 우선) — 불러오는 차례 · 「중요 설정」 목록 차례 · 부모가 없는 자식 = orphan (맨 위 · 불러오지 않음) */
static void plOrderAt(Plug *out, int *n, char *used, int k, int depth) {
    if (used[k] || depth > 8) return; used[k] = 1; PLG[k].depth = depth; out[(*n)++] = PLG[k];
    for (int i = 0; i < NPLG; i++) if (!used[i] && PLG[i].parent[0] && !_wcsicmp(PLG[i].parent, PLG[k].name)) plOrderAt(out, n, used, i, depth + 1);
}
static void plOrder(void) {
    static Plug out[32]; char used[32] = {0}; int n = 0;
    for (int i = 0; i < NPLG; i++) { PLG[i].orphan = PLG[i].parent[0] && plFind(PLG[i].parent) < 0; PLG[i].depth = 0; }
    for (int i = 0; i < NPLG; i++) if (!PLG[i].parent[0] || PLG[i].orphan) plOrderAt(out, &n, used, i, 0);
    for (int i = 0; i < NPLG; i++) if (!used[i]) { PLG[i].orphan = 1; plOrderAt(out, &n, used, i, 0); }   /* 부모가 돌고 도는 것 */
    memcpy(PLG, out, sizeof(Plug) * n); NPLG = n;
}
static void plScan(void) {
    static struct { wchar_t name[64]; HMODULE mod; void (*stop)(void); } keep[32]; int nk = 0;   /* 다시 읽어도 불러온 DLL (mod · stop) 은 그대로 (설정 창이 다시 읽음) */
    for (int i = 0; i < NPLG && nk < 32; i++) if (PLG[i].mod) { wcscpy(keep[nk].name, PLG[i].name); keep[nk].mod = PLG[i].mod; keep[nk].stop = PLG[i].stop; nk++; }
    NPLG = 0; wchar_t d[MAX_PATH], pat[MAX_PATH], lp[MAX_PATH]; plDir(d); if (!d[0]) return;
    char *list = NULL, *rml = NULL; DWORD ln = 0; plListPath(lp); if (lp[0]) list = readFileA(lp, &ln);
    plRmPath(lp); if (lp[0]) rml = readFileA(lp, &ln);   /* 다시 열 때 지울 것 */
    _snwprintf(pat, MAX_PATH, L"%ls\\*", d); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (NPLG >= 32 || f.cFileName[0] == L'.' || f.cFileName[0] == L'_') continue;
            Plug *p = &PLG[NPLG]; ZeroMemory(p, sizeof *p);
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {   /* .jbp 로 설치한 폴더: plugin.json 의 id · name · dll */
                wchar_t jp[MAX_PATH]; _snwprintf(jp, MAX_PATH, L"%ls\\%ls\\plugin.json", d, f.cFileName); jp[MAX_PATH - 1] = 0;
                DWORD jn = 0; char *js = readFileA(jp, &jn); if (!js) continue;
                JbpInfo in; char err[200]; int bad = jbpInfoParse(js, &in, err, sizeof err); free(js); if (bad || !in.dll[0]) continue;   /* 리눅스용 (.so) 만 든 것은 건너뜀 */
                wchar_t dll[256]; MultiByteToWideChar(CP_UTF8, 0, in.dll, -1, dll, 256); for (wchar_t *q = dll; *q; q++) if (*q == L'/') *q = L'\\';
                wcsncpy(p->name, f.cFileName, 63); MultiByteToWideChar(CP_UTF8, 0, in.name, -1, p->title, 128); p->title[127] = 0;
                MultiByteToWideChar(CP_UTF8, 0, in.parent, -1, p->parent, 64); p->parent[63] = 0;   /* 위계: 부모 id */
                MultiByteToWideChar(CP_UTF8, 0, in.version, -1, p->ver, 32); p->ver[31] = 0;
                p->verBad = jbpVerFit(&in, JDH_VERSION);   /* 지원 Dev. 판 (jdhMin · jdhMax · 0.9.5a) */
                if (in.jdhMin[0] || in.jdhMax[0]) { _snwprintf(p->range, 56, L"%hs ~ %hs", in.jdhMin, in.jdhMax); p->range[55] = 0; }
                _snwprintf(p->dir, MAX_PATH, L"%ls\\%ls", d, f.cFileName); p->dir[MAX_PATH - 1] = 0;
                _snwprintf(p->path, MAX_PATH, L"%ls\\%ls", p->dir, dll); p->path[MAX_PATH - 1] = 0;
            } else {
                size_t L = wcslen(f.cFileName); if (L < 5 || _wcsicmp(f.cFileName + L - 4, L".dll")) continue;
                wcsncpy(p->name, f.cFileName, 63); wcsncpy(p->title, f.cFileName, 127); _snwprintf(p->path, MAX_PATH, L"%ls\\%ls", d, f.cFileName); p->path[MAX_PATH - 1] = 0;
            }
            p->on = plInList(list, p->name); p->pendDel = plInList(rml, p->name);
            if (p->pendDel) p->on = 0;
            NPLG++;
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    free(list); free(rml);
    for (int i = 0; i < NPLG; i++) for (int j = 0; j < nk; j++) if (!_wcsicmp(PLG[i].name, keep[j].name)) { PLG[i].mod = keep[j].mod; PLG[i].stop = keep[j].stop; }
    plOrder();
}
static void plSaveList(void) {
    wchar_t lp[MAX_PATH]; plListPath(lp); if (!lp[0]) return;
    char *b = calloc(1, 32 * 200 + 1); size_t L = 0;
    for (int i = 0; i < NPLG; i++) if (PLG[i].on) { char nm[200]; WideCharToMultiByte(CP_UTF8, 0, PLG[i].name, -1, nm, 200, NULL, NULL); L += sprintf(b + L, "%s\n", nm); }
    writeFileA(lp, b, (DWORD)L); free(b);
}
static void plFireU(int ev, const wchar_t *arg);
static void plFire(int ev, const wchar_t *arg) { for (int i = 0; i < NPLE; i++) PLE[i].fn(ev, arg ? arg : L"", PLE[i].ud); plFireU(ev, arg ? arg : L""); }   /* + OS 공통 (UTF-8 · 0.10.1) */
/* 단축키 글자 → 가상 키 + Ctrl(1) · Shift(2) · Alt(4) */
static int plKeys(const wchar_t *k, UINT *vk, int *mods) {
    *vk = 0; *mods = 0; if (!k || !*k) return 0;
    wchar_t b[64]; wcsncpy(b, k, 63); b[63] = 0;
    for (wchar_t *t = b, *nx; t && *t; t = nx) {
        nx = wcschr(t, L'+'); if (nx) *nx++ = 0;
        while (*t == L' ') t++;
        if (!_wcsicmp(t, L"Ctrl")) *mods |= 1; else if (!_wcsicmp(t, L"Shift")) *mods |= 2; else if (!_wcsicmp(t, L"Alt")) *mods |= 4;
        else if ((t[0] == L'F' || t[0] == L'f') && t[1] >= L'1' && t[1] <= L'9') { int n = _wtoi(t + 1); if (n >= 1 && n <= 24) *vk = VK_F1 + n - 1; }
        else if (!t[1] && ((t[0] >= L'A' && t[0] <= L'Z') || (t[0] >= L'0' && t[0] <= L'9'))) *vk = t[0];
        else if (!t[1] && t[0] >= L'a' && t[0] <= L'z') *vk = t[0] - 32;
        else return 0;
    }
    return *vk != 0;
}
static int plKeyHook(MSG *m);
static int plKeyMsg(MSG *m) {   /* handleMsg 에서: 플러그인 단축키면 1 */
    if (!NPLC || (m->message != WM_KEYDOWN && m->message != WM_SYSKEYDOWN)) return 0;
    int mods = (GetKeyState(VK_CONTROL) < 0 ? 1 : 0) | (GetKeyState(VK_SHIFT) < 0 ? 2 : 0) | (GetKeyState(VK_MENU) < 0 ? 4 : 0);
    for (int i = 0; i < NPLC; i++) if (PLC[i].vk && PLC[i].vk == (UINT)m->wParam && PLC[i].mods == mods) { PLC[i].fn(PLC[i].ud); return 1; }
    return 0;
}
/* 도구 창: 왼쪽 도구 창 줄의 아이콘 · 누르면 프로젝트 창 자리에 */
static LRESULT CALLBACK PanelProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) { RECT r; GetClientRect(h, &r); HBRUSH b = CreateSolidBrush(TH.panel); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1; }
    if (msg == WM_CTLCOLORSTATIC) { SetTextColor((HDC)wp, TH.text); SetBkColor((HDC)wp, TH.panel); static HBRUSH pb; if (pb) DeleteObject(pb); pb = CreateSolidBrush(TH.panel); return (LRESULT)pb; }
    return DefWindowProcW(h, msg, wp, lp);
}
/* JdhHost 의 함수들 */
static void phLog(const wchar_t *t) { logLine(L"%ls", t ? t : L""); }
static void phStatus(const wchar_t *t) { status(L"%ls", t ? t : L""); }
static int phCommand(const wchar_t *menu, const wchar_t *keys, JdhCmdFn fn, void *ud) {
    if (NPLC >= 64 || !menu || !fn) return 0;
    PlCmd *c = &PLC[NPLC]; c->menu = _wcsdup(menu); c->keys = keys && *keys ? _wcsdup(keys) : NULL; c->fn = fn; c->ud = ud;
    if (keys && *keys && !plKeys(keys, &c->vk, &c->mods)) logLine(L"⚠ 플러그인 명령 '%ls' 의 단축키 '%ls' 을(를) 읽지 못했습니다", menu, keys);
    return ++NPLC;
}
static wchar_t *phText(void) { if (CURD < 0 || DOCS[CURD].kind) return NULL; int L; return editTextRE(&L); }
static void phSetText(const wchar_t *t) { if (CURD < 0 || DOCS[CURD].ro || DOCS[CURD].kind) return; CHARRANGE a = {0, -1}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&a); SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)(t ? t : L"")); }
static void phSel(int *a, int *b) { CHARRANGE cr = {0, 0}; if (CURD >= 0) SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr); if (a) *a = cr.cpMin; if (b) *b = cr.cpMax; }
static void phSelect(int a, int b) { if (CURD < 0) return; CHARRANGE cr = {a, b}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr); SendMessageW(hEdit, EM_SCROLLCARET, 0, 0); }
static void phReplace(const wchar_t *t) { if (CURD < 0 || DOCS[CURD].ro || DOCS[CURD].kind) return; SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)(t ? t : L"")); }
static const wchar_t *phFile(void) { return CURD >= 0 && DOCS[CURD].kind != 3 ? DOCS[CURD].path : L""; }
static const wchar_t *phProject(void) { return PROJ; }
static int phOpen(const wchar_t *p) { return p && openFile(p, 0) >= 0; }
static AcItem *PLAC; static int NPLAC;
static wchar_t *wdup0(const wchar_t *s) { return _wcsdup(s ? s : L""); }
static void phComplete(const wchar_t *lib, const wchar_t *label, const wchar_t *detail, const wchar_t *ins, const wchar_t *doc) {
    if (!label || !*label) return;
    AcItem it; it.lib = wdup0(lib && *lib ? lib : L"jawbreaker"); it.label = wdup0(label); it.kind = wdup0(L"func"); it.detail = wdup0(detail); it.ins = wdup0(ins && *ins ? ins : label); it.doc = wdup0(doc);
    PLAC = realloc(PLAC, sizeof(AcItem) * (NPLAC + 1)); PLAC[NPLAC++] = it;
    ACI = realloc(ACI, sizeof(AcItem) * (NACI + 1)); ACI[NACI++] = it;
}
static void plAcAppend(void) { if (!NPLAC) return; ACI = realloc(ACI, sizeof(AcItem) * (NACI + NPLAC)); memcpy(ACI + NACI, PLAC, sizeof(AcItem) * NPLAC); NACI += NPLAC; }
static int PLDOCS;
static void phDoc(const wchar_t *title, const wchar_t *text) {
    if (!title || !*title) return;
    wchar_t d[MAX_PATH], p[MAX_PATH]; plDir(d); if (!d[0]) return;
    _snwprintf(p, MAX_PATH, L"%ls\\_docs", d); p[MAX_PATH - 1] = 0; CreateDirectoryW(d, NULL); CreateDirectoryW(p, NULL);
    wchar_t nm[64]; int k = 0; for (const wchar_t *s = title; *s && k < 60; s++) nm[k++] = wcschr(L"\\/:*?\"<>|", *s) ? L'_' : *s; nm[k] = 0;
    _snwprintf(p, MAX_PATH, L"%ls\\_docs\\%ls.jbl", d, nm); p[MAX_PATH - 1] = 0;
    DWORD n; char *b = wideToUtf8(text ? text : L"", &n); writeFileA(p, b, n); free(b); PLDOCS = 1;
}
static void plDocsAdd(void) {   /* findDocs 에서: 플러그인이 넣은 설명서 쪽 */
    wchar_t d[MAX_PATH], pat[MAX_PATH]; plDir(d); if (!d[0] || !NPLOAD) return;
    _snwprintf(pat, MAX_PATH, L"%ls\\_docs\\*.jbl", d); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f); if (h == INVALID_HANDLE_VALUE) return;
    do { if (NDOC < 32) { _snwprintf(DOCP[NDOC], MAX_PATH, L"%ls\\_docs\\%ls", d, f.cFileName); DOCP[NDOC][MAX_PATH - 1] = 0; NDOC++; } } while (FindNextFileW(h, &f));
    FindClose(h);
}
static HWND phPanel(const wchar_t *title, const wchar_t *icon) {
    if (NPLP >= 8) return NULL;
    static int reg; HINSTANCE hi = GetModuleHandleW(NULL);
    if (!reg) { WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = PanelProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"JBDevPanel"; RegisterClassExW(&wc); reg = 1; }
    PlPanel *p = &PLP[NPLP]; wcsncpy(p->title, title ? title : L"", 63); p->title[63] = 0; wcsncpy(p->icon, icon && *icon ? icon : L"◆", 7); p->icon[7] = 0;
    p->h = CreateWindowExW(0, L"JBDevPanel", p->title, WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, hMain, NULL, hi, NULL);
    NPLP++; return p->h;
}
static HWND phSide(const wchar_t *title, const wchar_t *icon) {   /* 오른쪽 사이드바 (API II 덧붙임) — 창은 도구 창과 같은 JBDevPanel */
    if (NPLS >= 8) return NULL;
    HINSTANCE hi = GetModuleHandleW(NULL);
    { WNDCLASSEXW wc; if (!GetClassInfoExW(hi, L"JBDevPanel", &wc)) { ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = PanelProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"JBDevPanel"; RegisterClassExW(&wc); } }
    PlPanel *p = &PLS[NPLS]; wcsncpy(p->title, title ? title : L"", 63); p->title[63] = 0; wcsncpy(p->icon, icon && *icon ? icon : L"\u25E7", 7); p->icon[7] = 0;
    p->h = CreateWindowExW(0, L"JBDevPanel", p->title, WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, hMain, NULL, hi, NULL);
    if (SIDEOPEN[0] && !wcscmp(SIDEOPEN, p->title)) SIDEON = NPLS;   /* 지난번에 펼쳐 둔 것 */
    NPLS++; layout(); return p->h;
}
static HWND phBelow(const wchar_t *title) {   /* 폴더 트리 아래 창 — 창은 도구 창과 같은 JBDevPanel · 처음엔 숨김 */
    if (NPLW >= 4) return NULL;
    HINSTANCE hi = GetModuleHandleW(NULL);
    { WNDCLASSEXW wc; if (!GetClassInfoExW(hi, L"JBDevPanel", &wc)) { ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = PanelProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"JBDevPanel"; RegisterClassExW(&wc); } }
    PlPanel *p = &PLW[NPLW]; wcsncpy(p->title, title ? title : L"", 63); p->title[63] = 0; p->icon[0] = 0;
    p->h = CreateWindowExW(0, L"JBDevPanel", p->title, WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, hMain, NULL, hi, NULL);
    NPLW++; return p->h;
}
static void phBelowOn(HWND w, int on) {
    for (int k = 0; k < NPLW; k++) if (PLW[k].h == w) { int was = BELOWON; if (on) BELOWON = k; else if (BELOWON == k) BELOWON = -1; if (was != BELOWON) { layout(); InvalidateRect(hMain, NULL, FALSE); } }
}
static int belowVis(void) { return BELOWON >= 0 && CURD >= 0 && CURD < NDOCS && DOCS[CURD].kind == 3; }   /* 아이콘은 플러그인 탭 (Emulator) 을 볼 때만 — 코드 탭에서는 안 보임 */
static void belowSync(void) {   /* 아이콘이 사라지면 (코드 탭 · 실행 끝) 띄운 창도 닫고 폴더로 */
    if (BELOWSHOW && !belowVis()) { BELOWSHOW = 0; if (PANON < 0) EXPL = 1; }
}
static void phSideOn(HWND side, int on) {
    for (int k = 0; k < NPLS; k++) if (PLS[k].h == side) { int was = SIDEON; if (on) SIDEON = k; else if (SIDEON == k) SIDEON = -1; if (was != SIDEON) { layout(); viewSync(); InvalidateRect(hMain, NULL, FALSE); } }
}
static void phSideMax(HWND side, int on) { for (int k = 0; k < NPLS; k++) if (PLS[k].h == side) { if (on) SIDEON = k; SIDEMAX = on == 2 ? 2 : on != 0; layout(); viewSync(); InvalidateRect(hMain, NULL, TRUE); } }
static int phSideShown(HWND side) { for (int k = 0; k < NPLS; k++) if (PLS[k].h == side) return SIDEON == k; return 0; }
static void phOn(JdhEvFn fn, void *ud) { if (fn && NPLE < 64) { PLE[NPLE].fn = fn; PLE[NPLE].ud = ud; NPLE++; } }
static void phFree(void *p) { free(p); }
static int phOption(const wchar_t *key, const wchar_t *label, int def) {   /* 설정 「표시」 탭의 체크 상자 */
    PlOpt *o = poptFind(key ? key : L"", 1); if (!o) return def != 0;
    wcsncpy(o->label, label && *label ? label : key, 95); o->label[95] = 0; o->reg = 1; if (o->val < 0) o->val = def != 0; return o->val;
}
/* 언어: 플러그인의 글 = plugins\<id>\lang\<언어>.json ({"KEY": "글"} · UTF-8) — 언어마다 한 번 읽어 둠 · 지금 언어 → en → ko → key */
typedef struct { wchar_t id[64]; int lang, n; wchar_t **k, **v; } PlTr;
static PlTr *PTRS; static int NPTRS;
static wchar_t *jsStr(const char **pp) {   /* "…" 하나 (\" \\ \/ \n \t \r \b \f \uXXXX) → 새 UTF-16 */
    const char *p = *pp; if (*p != '"') return NULL; p++;
    char *u = malloc(strlen(p) + 1), *o = u;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) { p++; char c = *p++;
            if (c == 'n') *o++ = '\n'; else if (c == 't') *o++ = '\t'; else if (c == 'r') *o++ = '\r'; else if (c == 'b') *o++ = '\b'; else if (c == 'f') *o++ = '\f';
            else if (c == 'u') { unsigned cp = 0; for (int i = 0; i < 4 && *p; i++, p++) cp = cp * 16 + (unsigned)(isdigit((unsigned char)*p) ? *p - '0' : (tolower((unsigned char)*p) - 'a' + 10));
                if (cp >= 0xD800 && cp < 0xDC00 && p[0] == '\\' && p[1] == 'u') { unsigned lo = 0; p += 2; for (int i = 0; i < 4 && *p; i++, p++) lo = lo * 16 + (unsigned)(isdigit((unsigned char)*p) ? *p - '0' : (tolower((unsigned char)*p) - 'a' + 10)); cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); }
                if (cp < 0x80) *o++ = (char)cp; else if (cp < 0x800) { *o++ = (char)(0xC0 | cp >> 6); *o++ = (char)(0x80 | (cp & 63)); }
                else if (cp < 0x10000) { *o++ = (char)(0xE0 | cp >> 12); *o++ = (char)(0x80 | (cp >> 6 & 63)); *o++ = (char)(0x80 | (cp & 63)); }
                else { *o++ = (char)(0xF0 | cp >> 18); *o++ = (char)(0x80 | (cp >> 12 & 63)); *o++ = (char)(0x80 | (cp >> 6 & 63)); *o++ = (char)(0x80 | (cp & 63)); } }
            else *o++ = c; }
        else *o++ = *p++;
    }
    *o = 0; if (*p == '"') p++; *pp = p;
    int m = MultiByteToWideChar(CP_UTF8, 0, u, -1, NULL, 0); wchar_t *w = malloc(sizeof(wchar_t) * (m > 0 ? m : 1)); w[0] = 0; if (m > 0) MultiByteToWideChar(CP_UTF8, 0, u, -1, w, m); free(u); return w;
}
static PlTr *plTrGet(const wchar_t *id, int lang) {
    for (int i = 0; i < NPTRS; i++) if (PTRS[i].lang == lang && !wcscmp(PTRS[i].id, id)) return &PTRS[i];
    PTRS = realloc(PTRS, sizeof(PlTr) * (NPTRS + 1)); PlTr *t = &PTRS[NPTRS++]; memset(t, 0, sizeof *t); wcsncpy(t->id, id, 63); t->lang = lang;
    wchar_t d[MAX_PATH], p[MAX_PATH]; plDir(d); if (!d[0]) return t;
    _snwprintf(p, MAX_PATH, L"%ls\\%ls\\lang\\%ls.json", d, id, LANGCODE[lang]); p[MAX_PATH - 1] = 0;
    DWORD n; char *b = readFileA(p, &n); if (!b) return t;
    const char *q = b; if ((unsigned char)q[0] == 0xEF && (unsigned char)q[1] == 0xBB && (unsigned char)q[2] == 0xBF) q += 3;
    while (*q && *q != '{') q++; if (*q) q++;
    for (;;) {
        while (*q && (isspace((unsigned char)*q) || *q == ',')) q++;
        if (*q != '"') break; wchar_t *k = jsStr(&q); while (*q && isspace((unsigned char)*q)) q++; if (*q != ':') { free(k); break; } q++; while (*q && isspace((unsigned char)*q)) q++;
        wchar_t *v = jsStr(&q); if (!v) { free(k); break; }   /* 글이 아닌 값 (숫자 · 객체) 은 쓰지 않음 — 거기서 멈춤 */
        t->k = realloc(t->k, sizeof(wchar_t *) * (t->n + 1)); t->v = realloc(t->v, sizeof(wchar_t *) * (t->n + 1)); t->k[t->n] = k; t->v[t->n] = v; t->n++;
    }
    free(b); return t;
}
static const wchar_t *phLang(void) { return LANGCODE[LANG]; }
static int phSetting(const wchar_t *label, JdhCmdFn fn, void *ud) {   /* 설정 「기능」 탭의 플러그인 설정 단추 */
    if (!fn || !label || NPLSET >= 16) return 0; PlSet *p = &PLSET[NPLSET++]; wcsncpy(p->label, label, 63); p->label[63] = 0; p->fn = fn; p->ud = ud; return NPLSET;
}
static const wchar_t *phTr(const wchar_t *id, const wchar_t *key) {
    if (!id || !key || !*id || wcschr(id, L'\\') || wcschr(id, L'/') || wcsstr(id, L"..")) return key ? key : L"";
    int order[3] = {LANG, 1, 0};
    for (int o = 0; o < 3; o++) { PlTr *t = plTrGet(id, order[o]); for (int i = 0; i < t->n; i++) if (!wcscmp(t->k[i], key)) return t->v[i]; }
    return key;
}
static int phOptGet(const wchar_t *key) { PlOpt *o = poptFind(key ? key : L"", 0); return o && o->val > 0; }
static JdhColor phColor(int w) {
    switch (w) { case JDH_C_BG: return TH.bg; case JDH_C_PANEL: return TH.panel; case JDH_C_TEXT: return TH.text; case JDH_C_DIM: return TH.dim; case JDH_C_ACCENT: return TH.accent;
    case JDH_C_PANEL2: return TH.panel2; case JDH_C_DEEP: return TH.deep; case JDH_C_ACCENT2: return TH.accent2;
    case JDH_C_KEYWORD: return SY.pink; case JDH_C_TYPE: return SY.mint; case JDH_C_STRING: return SY.yellow; case JDH_C_NUMBER: return SY.violet; case JDH_C_COMMENT: return SY.com; case JDH_C_CODE: return SY.code; case JDH_C_ERROR: return SY.red;
    default: return TH.line; }
}
/* ---- API 2 ---- */
static int phTheme(const JdhTheme *t) {
    if (!t || !t->name || !*t->name || NPTH >= 16) return 0;
    PlTheme *p = &PTH[NPTH]; wcsncpy(p->name, t->name, 31); p->name[31] = 0; p->light = t->light != 0;
    p->th = p->light ? TH_LIGHT : TH_MONO; p->sy = p->light ? SY_LIGHT : SY_DARK;   /* JDH_NOCOLOR = 바탕 테마의 색 */
    COLORREF *u = (COLORREF *)&p->th, *y = (COLORREF *)&p->sy;
    for (int i = 0; i < 9; i++) if (t->ui[i] != JDH_NOCOLOR) u[i] = (COLORREF)(t->ui[i] & 0xFFFFFF);
    for (int i = 0; i < 10; i++) if (t->syn[i] != JDH_NOCOLOR) y[i] = (COLORREF)(t->syn[i] & 0xFFFFFF);
    return 3 + NPTH++;
}
static LRESULT CALLBACK PlViewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) { RECT r; GetClientRect(h, &r); HBRUSH b = CreateSolidBrush(TH.bg); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1; }
    if (msg == WM_CTLCOLORSTATIC) { SetTextColor((HDC)wp, TH.text); SetBkColor((HDC)wp, TH.bg); static HBRUSH vb; if (vb) DeleteObject(vb); vb = CreateSolidBrush(TH.bg); return (LRESULT)vb; }
    return DefWindowProcW(h, msg, wp, lp);
}
static int plViewFor(int d) {   /* 그 탭의 확장자를 맡은 켜진 view (없으면 -1) */
    if (d < 0 || d >= NDOCS || !NPLV) return -1;
    if (DOCS[d].kind == 3) return DOCS[d].pv > 0 ? DOCS[d].pv - 1 : -1;   /* 플러그인 탭 */
    if (DOCS[d].kind) return -1;
    const wchar_t *dot = wcsrchr(DOCS[d].path, L'.'), *sl = wcsrchr(DOCS[d].path, L'\\'); if (!dot || (sl && dot < sl)) return -1;
    size_t L = wcslen(dot);
    for (int k = 0; k < NPLV; k++) { if (!PLV[k].on || PLV[k].tab) continue;
        for (const wchar_t *e = PLV[k].exts; (e = wcsstr(e, dot)); e += L) {   /* L".jb;.jbl" — 정확히 그 항목만 (대소문자는 그대로) */
            if ((e == PLV[k].exts || e[-1] == L';' || e[-1] == L' ') && (!e[L] || e[L] == L';' || e[L] == L' ')) return k; } }
    return -1;
}
static HWND phView(const wchar_t *exts) {
    if (!exts || !*exts || NPLV >= 8) return NULL;
    static int reg; HINSTANCE hi = GetModuleHandleW(NULL);
    if (!reg) { WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = PlViewProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"JBDevPlView"; RegisterClassExW(&wc); reg = 1; }
    PlView *v = &PLV[NPLV]; wcsncpy(v->exts, exts, 127); v->exts[127] = 0; v->on = 1;
    v->h = CreateWindowExW(0, L"JBDevPlView", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, hMain, NULL, hi, NULL);
    NPLV++; layout(); return v->h;
}
static HWND phTabView(const wchar_t *title) {   /* 플러그인 탭 (API II) — 창은 view 와 같은 JBDevPlView */
    if (!title || !*title) return NULL;
    HWND h = phView(L"\x01"); if (!h) return NULL;   /* 확장자 목록 대신 표시 (tab = 1 이라 파일에는 안 맞음) */
    PlView *v = &PLV[NPLV - 1]; v->tab = 1; wcsncpy(v->exts, title, 63); v->exts[63] = 0; for (wchar_t *q = v->exts; *q; q++) if (*q == L'\\') *q = L'/';
    return h;
}
static void phTabOpen(HWND h, int show) {
    int k = -1; for (int i = 0; i < NPLV; i++) if (PLV[i].h == h && PLV[i].tab) k = i; if (k < 0) return;
    for (int i = 0; i < NDOCS; i++) if (DOCS[i].kind == 3 && DOCS[i].pv == k + 1) { if (show && i != CURD) { docStash(); docShow(i); } return; }
    if (NDOCS >= MAXDOC) return;
    memmove(DOCS + 1, DOCS, sizeof(Doc) * NDOCS); NDOCS++; if (CURD >= 0) CURD++;   /* 맨 앞에 */
    Doc *d = &DOCS[0]; ZeroMemory(d, sizeof *d); wcsncpy(d->path, PLV[k].exts, MAX_PATH - 1); d->ro = 1; d->kind = 3; d->pv = k + 1;
    tabsChanged();
    if (show || CURD < 0) { docStash(); docShow(0); }
}
/* 실행 · 위계 — runEnv = ▶ · 🐞 실행에만 들어가는 JDH_RUN_* 환경 변수 (runEnvApply 가 그 순간에만 넣었다 뺌) */
static void cmdStop(void); static int childRunning(void) { return childProc != NULL; }
static void phRunEnv(const wchar_t *name, const wchar_t *value) {
    if (!name || wcsncmp(name, L"JDH_RUN_", 8) || wcslen(name) >= 64) return;   /* 컴파일러 설정 (ENVKEEP) 은 못 건드림 */
    int k = -1; for (int i = 0; i < NRENV; i++) if (!wcscmp(RENV[i].n, name)) k = i;
    if (!value || !value[0]) { if (k >= 0) RENV[k] = RENV[--NRENV]; return; }
    if (k < 0) { if (NRENV >= 16) return; k = NRENV++; wcscpy(RENV[k].n, name); }
    wcsncpy(RENV[k].v, value, 1023); RENV[k].v[1023] = 0;
}
static int phRun(void) { if (childRunning() || !PROJ[0]) return 0; cmdRun(); return childRunning(); }
static void phStop(void) { cmdStop(); }
static int phRunning(void) { return childRunning(); }
static HMODULE phPlugin(const wchar_t *id) { int k = id ? plFind(id) : -1; return k >= 0 ? PLG[k].mod : NULL; }
static void phViewOn(HWND h, int on) { for (int k = 0; k < NPLV; k++) if (PLV[k].h == h) { PLV[k].on = on != 0; viewSync(); if (!on && CURD >= 0) SetFocus(hEdit); } }
static void phHide(int pane, int hidden) {
    if (pane < JDH_PANE_TOOLBAR || pane > JDH_PANE_RIGHT) return;
    HIDEP[pane] = hidden != 0;
    if (pane == JDH_PANE_LOG) LOGV = !hidden;   /* 로그 · 프로젝트는 도구 창 줄 아이콘으로 다시 열 수도 있음 */
    if (pane == JDH_PANE_PROJECT && !hidden && !EXPL && PANON < 0) EXPL = 1;
    layout(); RedrawWindow(hMain, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
static HWND hTip;
static int phButton(const wchar_t *icon, const wchar_t *tip, JdhCmdFn fn, void *ud) {
    if (NPLB >= 8 || !fn) return 0;
    PlBtn *b = &PLB[NPLB]; wcsncpy(b->icon, icon && *icon ? icon : L"◆", 7); b->icon[7] = 0; wcsncpy(b->tip, tip ? tip : L"", 127); b->tip[127] = 0; b->fn = fn; b->ud = ud;
    b->h = mkBtn(hMain, ID_PLB_FIRST + NPLB, b->icon, BS_J_ICON);
    if (b->tip[0]) {   /* 마우스를 올리면 풍선 도움말 */
        if (!hTip) hTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hMain, NULL, GetModuleHandleW(NULL), NULL);
        TOOLINFOW ti; ZeroMemory(&ti, sizeof ti); ti.cbSize = sizeof ti; ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS; ti.hwnd = hMain; ti.uId = (UINT_PTR)b->h; ti.lpszText = b->tip;
        SendMessageW(hTip, TTM_ADDTOOLW, 0, (LPARAM)&ti); }
    NPLB++; layout(); return NPLB;
}
static void projTips(void) {   /* 프로젝트 창 머리 단추의 풍선 도움말 (언어가 바뀌면 다시) */
    if (!hTip) hTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hMain, NULL, GetModuleHandleW(NULL), NULL);
    const int b[5] = {B_ADDFILE, B_ADDDIR, B_RENAMEB, B_DELB, B_MOREB}; const int t[5] = {S_NEWFILE, S_NEWDIR, S_RENAME, S_DELETE, S_MORE};
    for (int i = 0; i < 5; i++) { TOOLINFOW ti; ZeroMemory(&ti, sizeof ti); ti.cbSize = sizeof ti; ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS; ti.hwnd = hMain; ti.uId = (UINT_PTR)hBtn[b[i]]; ti.lpszText = (wchar_t *)T(t[i]);
        SendMessageW(hTip, TTM_DELTOOLW, 0, (LPARAM)&ti); SendMessageW(hTip, TTM_ADDTOOLW, 0, (LPARAM)&ti); }
}
static void phMenuHide(int item, int hidden) { if (item >= 1 && item < 16) MHIDE[item] = hidden != 0; }
typedef struct { JdhKeyFn fn; void *ud; } PlKey; static PlKey PLK[16]; static int NPLK;
typedef struct { JdhPaintFn fn; void *ud; } PlPaint; static PlPaint PLPT[16]; static int NPLPT;
static void phKey(JdhKeyFn fn, void *ud) { if (fn && NPLK < 16) { PLK[NPLK].fn = fn; PLK[NPLK].ud = ud; NPLK++; } }
static void phPaint(JdhPaintFn fn, void *ud) { if (fn && NPLPT < 16) { PLPT[NPLPT].fn = fn; PLPT[NPLPT].ud = ud; NPLPT++; if (hMain) InvalidateRect(hMain, NULL, FALSE); } }
static void phRelayout(void) { layout(); }
static int plKeyHook(MSG *m) {   /* API 2 key: 1 = 플러그인이 먹음 */
    if (!NPLK || (m->message != WM_KEYDOWN && m->message != WM_SYSKEYDOWN && m->message != WM_CHAR)) return 0;
    for (int i = 0; i < NPLK; i++) if (PLK[i].fn(m->message, m->wParam, m->lParam, m->hwnd, PLK[i].ud)) return 1;
    return 0;
}
static void plPaint(HDC dc, const RECT *r) { for (int i = 0; i < NPLPT; i++) PLPT[i].fn(dc, r, PLPT[i].ud); }
static JdhHost HOST;
static void plApplyNew(void) {   /* 0.9.7a: 불러온 채로 설치한 새 판 (plugins\_new\<id>) 을 불러오기 전에 제자리로 */
    wchar_t d[MAX_PATH], nd[MAX_PATH], pat[MAX_PATH]; plDir(d); if (!d[0]) return;
    _snwprintf(nd, MAX_PATH, L"%ls\\_new", d); nd[MAX_PATH - 1] = 0; if (GetFileAttributesW(nd) == INVALID_FILE_ATTRIBUTES) return;
    _snwprintf(pat, MAX_PATH, L"%ls\\*", nd); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (f.cFileName[0] == L'.' || !(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            wchar_t src[MAX_PATH], dst[MAX_PATH]; _snwprintf(src, MAX_PATH, L"%ls\\%ls", nd, f.cFileName); _snwprintf(dst, MAX_PATH, L"%ls\\%ls", d, f.cFileName); src[MAX_PATH - 1] = dst[MAX_PATH - 1] = 0;
            if (GetFileAttributesW(dst) != INVALID_FILE_ATTRIBUTES) { plDelTree(dst); RemoveDirectoryW(dst); }
            if (MoveFileW(src, dst)) logLine(L"🧩 %ls ✔ (new)", f.cFileName); else { plDelTree(src); RemoveDirectoryW(src); }
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    RemoveDirectoryW(nd);
}
static void plRemovePending(void) {   /* 0.9.5a: 쓰던 중에 「제거」 한 플러그인을 불러오기 전에 지움 (휴지통 · 안전 모드도) */
    wchar_t rp[MAX_PATH], d[MAX_PATH]; plRmPath(rp); plDir(d); if (!rp[0] || !d[0]) return;
    DWORD n = 0; char *b = readFileA(rp, &n); if (!b) return;
    for (char *ln = b, *nx; ln && *ln; ln = nx) {
        nx = strchr(ln, '\n'); if (nx) *nx++ = 0; size_t L = strlen(ln); while (L && (ln[L - 1] == '\r' || ln[L - 1] == ' ')) ln[--L] = 0;
        if (!L || strstr(ln, "..") || strpbrk(ln, "\\/:")) continue;   /* 플러그인 폴더 안의 이름만 */
        wchar_t w[64], q[MAX_PATH]; MultiByteToWideChar(CP_UTF8, 0, ln, -1, w, 64); w[63] = 0; _snwprintf(q, MAX_PATH, L"%ls\\%ls", d, w); q[MAX_PATH - 1] = 0;
        if (GetFileAttributesW(q) != INVALID_FILE_ATTRIBUTES && plTrash(q)) logLine(T(S_PL_REMOVED), w);
    }
    free(b); DeleteFileW(rp);
    plScan(); plSaveList();   /* 지운 것은 켜진 목록에서도 뺌 */
}
/* 0.9.9 공식 플러그인 (설치본 bin\..\plugins\*.jbp · 설치 파일 · jdh update 가 넣음) 을 플러그인 폴더에 풀어 둠 — 켜지는 않음 (「플러그인 적용」 에서 켬)
 *   기록 plugins\_bundled.txt (한 줄 = "id crc") — 처음 보는 묶음 = 넣음 · 묶음이 바뀌면 (crc) 설치된 것이 그보다 새 판이 아닐 때만 바꿈
 *   지운 공식 플러그인은 되살리지 않음 (기록에 있고 폴더가 없음) · 복구 설치는 플러그인 폴더째 지우므로 다시 들어옴 */
static void plBundled(void) {
    wchar_t pd[MAX_PATH], bd[MAX_PATH], pat[MAX_PATH], lp[MAX_PATH]; plDir(pd); if (!pd[0] || !BINDIR[0]) return;
    _snwprintf(bd, MAX_PATH, L"%ls\\..\\plugins", BINDIR); bd[MAX_PATH - 1] = 0; if (!dirExists(bd)) return;
    _snwprintf(pat, MAX_PATH, L"%ls\\*.jbp", bd); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f); if (h == INVALID_HANDLE_VALUE) return;
    { wchar_t up[MAX_PATH]; wcscpy(up, pd); wchar_t *sl = wcsrchr(up, L'\\'); if (sl) { *sl = 0; CreateDirectoryW(up, NULL); } CreateDirectoryW(pd, NULL); }
    _snwprintf(lp, MAX_PATH, L"%ls\\_bundled.txt", pd); lp[MAX_PATH - 1] = 0;
    DWORD ln = 0; char *led = readFileA(lp, &ln); char out[4096]; int on = 0; out[0] = 0; int changed = 0;
    do {
        wchar_t fp[MAX_PATH]; _snwprintf(fp, MAX_PATH, L"%ls\\%ls", bd, f.cFileName); fp[MAX_PATH - 1] = 0;
        DWORD n = 0; char *z = readFileA(fp, &n); if (!z) continue;
        JbpInfo in; char err[200]; if (jbpCheck((const uint8_t *)z, n, &in, JDH_PLUGIN_API, err, sizeof err)) { free(z); continue; }
        unsigned crc = jbpCrc((const uint8_t *)z, n);
        unsigned old = 0; int seen = 0;   /* 기록에서 이 id */
        if (led) { size_t il = strlen(in.id); for (char *q = led; q && *q; ) { if (!strncmp(q, in.id, il) && q[il] == ' ') { seen = 1; old = (unsigned)strtoul(q + il + 1, NULL, 16); break; } q = strchr(q, '\n'); if (q) q++; } }
        wchar_t wid[64]; MultiByteToWideChar(CP_UTF8, 0, in.id, -1, wid, 64); wid[63] = 0;
        JbpDst ds; _snwprintf(ds.dir, MAX_PATH, L"%ls\\%ls", pd, wid); ds.dir[MAX_PATH - 1] = 0;
        int have = dirExists(ds.dir), put = 0;
        if (!seen || old != crc) {
            if (!have) put = !seen;   /* 지운 것은 되살리지 않음 */
            else {   /* 설치된 판이 더 새것이면 (사용자가 따로 받은 것) 그대로 */
                wchar_t jp[MAX_PATH]; _snwprintf(jp, MAX_PATH, L"%ls\\plugin.json", ds.dir); jp[MAX_PATH - 1] = 0;
                DWORD jn = 0; char *js = readFileA(jp, &jn); JbpInfo cur; char e2[200];
                put = !js || jbpInfoParse(js, &cur, e2, sizeof e2) || !cur.version[0] || !in.version[0] || jbpVerCmp(cur.version, in.version, 0) <= 0; free(js);
            }
        }
        if (put) {
            if (have) { plDelTree(ds.dir); RemoveDirectoryW(ds.dir); }
            CreateDirectoryW(ds.dir, NULL);
            if (jbpExtract((const uint8_t *)z, n, jbpPutWin, &ds, err, sizeof err)) { plDelTree(ds.dir); RemoveDirectoryW(ds.dir); }
            else if (!have) { wchar_t wn[128], wv[32]; MultiByteToWideChar(CP_UTF8, 0, in.name, -1, wn, 128); wn[127] = 0; MultiByteToWideChar(CP_UTF8, 0, in.version, -1, wv, 32); wv[31] = 0; logLine(T(S_PL_BUNDLED), wn, wv); }
            if (put && !have && !seen && (!strcmp(in.id, "git") || !strcmp(in.id, "guide")) && dirExists(ds.dir)) {   /* Git · 명령어 가이드는 처음 넣을 때 켬 (켜진 목록에 폴더 이름) */
                wchar_t lp2[MAX_PATH]; plListPath(lp2); DWORD ln2 = 0; char *l2 = lp2[0] ? readFileA(lp2, &ln2) : NULL;
                if (lp2[0] && !plInList(l2, in.id[1] == 'i' ? L"git" : L"guide")) { size_t L2 = l2 ? strlen(l2) : 0; char *nb = malloc(L2 + 80); if (nb) { memcpy(nb, l2 ? l2 : "", L2); if (L2 && nb[L2 - 1] != '\n') nb[L2++] = '\n'; int nl = snprintf(nb + L2, 72, "%s\n", in.id); writeFileA(lp2, nb, (DWORD)(L2 + nl)); free(nb); } }
                free(l2);
            }
        }
        if (!seen || old != crc) changed = 1;
        if (on < (int)sizeof out - 100) on += snprintf(out + on, sizeof out - on, "%s %08x\n", in.id, crc);
        free(z);
    } while (FindNextFileW(h, &f));
    FindClose(h);
    if (led) {   /* 지금 묶음에 없는 id 의 기록은 그대로 둠 */
        for (char *q = led, *nx; q && *q; q = nx) { nx = strchr(q, '\n'); if (nx) *nx++ = 0; char id[64]; if (sscanf(q, "%63s", id) != 1) continue; char key[70]; snprintf(key, sizeof key, "%s ", id);
            if (!strstr(out, key) && on < (int)sizeof out - 100) on += snprintf(out + on, sizeof out - on, "%s\n", q); }
        free(led);
    }
    if (changed) writeFileA(lp, out, (DWORD)on);
}
/* 플러그인이 Dev. 를 멈추게 하면 그 플러그인을 저절로 끔
 *   ① 멈춤 처리기 (SetUnhandledExceptionFilter): 멈춘 자리부터 호출 스택을 거슬러 올라가며 (x64 unwind 정보 · 64 단까지) 처음 만나는 플러그인 DLL = 원인
 *      → %APPDATA%\JDH\plugins-crash.txt 에 그 id 를 덧붙임 (처리기 안에서는 힙 · 잠금을 쓰지 않음: 미리 만든 경로 · 스택 버퍼 · CreateFile 만)
 *      · Dev. 코드에서 멈췄어도 그 위에 플러그인이 부른 자리가 있으면 그 플러그인 (예: 플러그인이 잘못된 값으로 HOST 함수를 부름)
 *      · 스택 어디에도 플러그인이 없으면 아무것도 끄지 않음 (Dev. 자체의 버그)
 *   ② 불러오기 지킴: LoadLibrary (DllMain) · jdh_plugin_init 을 부르기 전에 plugins-loading.txt 에 id → 끝나면 지움
 *      (처리기가 못 잡는 멈춤 · 끝없이 도는 init 을 작업 관리자로 끈 것도 다음에 앎)
 *   다음에 열 때 (plLoadAll · 안전 모드에서도): 두 파일의 id 를 끄고 (그 자식도) plugins.txt 에 저장 · 알림 · 두 파일을 지움 — 다시 켜는 것은 「플러그인 적용」 */
static wchar_t PLCRASH_P[MAX_PATH], PLLOAD_P[MAX_PATH];
static LPTOP_LEVEL_EXCEPTION_FILTER plPrevFilter;
static void plCrashPaths(void) {
    wchar_t a[MAX_PATH]; DWORD n = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH); PLCRASH_P[0] = PLLOAD_P[0] = 0; if (!n || n >= MAX_PATH - 40) return;
    _snwprintf(PLCRASH_P, MAX_PATH, L"%ls\\JDH\\plugins-crash.txt", a); PLCRASH_P[MAX_PATH - 1] = 0;
    _snwprintf(PLLOAD_P, MAX_PATH, L"%ls\\JDH\\plugins-loading.txt", a); PLLOAD_P[MAX_PATH - 1] = 0;
}
static int plOwnerOf(DWORD64 pc) {   /* 그 주소가 든 DLL 이 불러온 플러그인이면 번호 · 아니면 -1 */
    HMODULE m = NULL;
    if (!pc || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(ULONG_PTR)pc, &m) || !m) return -1;
    for (int i = 0; i < NPLG; i++) if (PLG[i].mod == m) return i;
    return -1;
}
static void plMarkName(const wchar_t *path, const wchar_t *name, int append) {   /* 한 줄 = id (UTF-8) · 처리기에서도 부름: 힙 없음 */
    if (!path[0]) return; char u[200]; int k = WideCharToMultiByte(CP_UTF8, 0, name, -1, u, 198, NULL, NULL); if (k <= 1) return; u[k - 1] = '\n';
    HANDLE f = CreateFileW(path, append ? FILE_APPEND_DATA : GENERIC_WRITE, 0, NULL, append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return; DWORD wr; WriteFile(f, u, (DWORD)k, &wr, NULL); FlushFileBuffers(f); CloseHandle(f);
}
static LONG WINAPI plCrashFilter(EXCEPTION_POINTERS *ep) {
    static volatile LONG once;
    if (!InterlockedExchange(&once, 1)) {
        int who = -1;
#ifdef _WIN64
        CONTEXT c = *ep->ContextRecord; NT_TIB *tib = (NT_TIB *)NtCurrentTeb();
        DWORD64 lo = (DWORD64)(ULONG_PTR)tib->StackLimit, hi = (DWORD64)(ULONG_PTR)tib->StackBase;
        for (int f = 0; f < 64 && c.Rip; f++) {
            if ((who = plOwnerOf(c.Rip)) >= 0) break;
            DWORD64 base = 0; PRUNTIME_FUNCTION fe = RtlLookupFunctionEntry(c.Rip, &base, NULL);
            if (fe) { PVOID hd = NULL; DWORD64 est = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, fe, &c, &hd, &est, NULL); }
            else { if (c.Rsp < lo || c.Rsp + 8 > hi) break; c.Rip = *(DWORD64 *)(ULONG_PTR)c.Rsp; c.Rsp += 8; }   /* 잎 함수 (unwind 정보 없음): 돌아갈 주소 = 스택 맨 위 */
            if (c.Rsp < lo || c.Rsp > hi) break;
        }
#else
        who = plOwnerOf((DWORD64)(ULONG_PTR)ep->ExceptionRecord->ExceptionAddress);   /* 32 비트: 멈춘 자리만 */
#endif
        if (who >= 0) plMarkName(PLCRASH_P, PLG[who].name, 1);
        if (SELFTEST) TerminateProcess(GetCurrentProcess(), 3);   /* 시험: 오류 보고 창 없이 끝남 */
    }
    return plPrevFilter ? plPrevFilter(ep) : EXCEPTION_CONTINUE_SEARCH;   /* 원래대로 (Windows 오류 보고) */
}
static void plCrashApply(void) {   /* 지난번에 멈추게 한 플러그인을 끔 */
    const wchar_t *ps[2] = {PLCRASH_P, PLLOAD_P}; wchar_t names[600]; names[0] = 0; int off = 0;
    for (int j = 0; j < 2; j++) {
        if (!ps[j][0]) continue; DWORD n = 0; char *b = readFileA(ps[j], &n); if (!b) continue;
        for (char *ln = b, *nx; ln && *ln; ln = nx) {
            nx = strchr(ln, '\n'); if (nx) *nx++ = 0; size_t L = strlen(ln); while (L && (ln[L - 1] == '\r' || ln[L - 1] == ' ')) ln[--L] = 0; if (!L) continue;
            wchar_t w[64]; MultiByteToWideChar(CP_UTF8, 0, ln, -1, w, 64); w[63] = 0; int k = plFind(w);
            if (k < 0 || !PLG[k].on) continue;
            PLG[k].on = 0; off++; if (names[0]) wcsncat(names, L", ", 599 - wcslen(names)); wcsncat(names, PLG[k].title[0] ? PLG[k].title : PLG[k].name, 599 - wcslen(names));
        }
        free(b); DeleteFileW(ps[j]);
    }
    if (!off) return;
    plCascadeOff(); plSaveList();   /* 부모를 끄면 자식도 */
    if (SELFTEST) logLine(L"[selftest] plugin crash off=%ls", names);
    msgf(MB_ICONWARNING, T(S_PL_CRASHOFF), names);
}
/* ================= OS 공통 칸 (API II 에 덧붙임 · u* · cv*) — 리눅스 Dev. (src/linux/jbdev_plug.c) 와 같은 뜻
 *   글 = UTF-8 · 위치 = UTF-8 바이트 · 색 = JdhColor · 창 = 번호 (Dev. 의 JBDevPanel · JBDevPlView 를 서브클래싱해 그리기 · 입력을 플러그인 함수로) */
static wchar_t *u8w(const char *s) {   /* UTF-8 → wchar_t (새 글 · NULL = "") */
    if (!s) s = ""; int m = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0); wchar_t *w = malloc((size_t)(m > 0 ? m : 1) * sizeof(wchar_t)); if (m > 0) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, m); else w[0] = 0; return w;
}
static char *w8u(const wchar_t *w) { DWORD n; return wideToUtf8(w ? w : L"", &n); }   /* wchar_t → UTF-8 (줄 끝 \n · 새 글) */
static int u16len8(const wchar_t *w, int i) { wchar_t c = w[i]; if (c == L'\r' || c < 0x80) return 1; if (c < 0x800) return 2; if (c >= 0xD800 && c < 0xDC00) return 4; if (c >= 0xDC00 && c < 0xE000) return 0; return 3; }
static int w16ToByte(const wchar_t *w, int idx) { int b = 0; for (int i = 0; i < idx && w[i]; i++) b += u16len8(w, i); return b; }
static int byteToW16(const wchar_t *w, int b) { int i = 0, acc = 0; while (w[i] && acc < b) { acc += u16len8(w, i); i++; if (w[i] >= 0xDC00 && w[i] < 0xE000) i++; } return i; }
#define U8W_(s, body) do { wchar_t *w_ = u8w(s); body; free(w_); } while (0)
static void uLogW(const char *t) { U8W_(t, phLog(w_)); }
static void uStatusW(const char *t) { U8W_(t, phStatus(w_)); }
static int uCommandW(const char *m, const char *k, JdhCmdFn fn, void *ud) { wchar_t *a = u8w(m), *b = k && *k ? u8w(k) : NULL; int r = phCommand(a, b, fn, ud); free(a); free(b); return r; }   /* 메뉴 글 · 단축키는 Dev. 가 복사함 */
static int uButtonW(const char *icon, const char *tip, JdhCmdFn fn, void *ud) { wchar_t *a = u8w(icon), *b = u8w(tip); int r = phButton(a, b, fn, ud); free(a); free(b); return r; }
static char *uTextW(void) { wchar_t *w = phText(); if (!w) return NULL; char *u = w8u(w); free(w); return u; }
static void uSetTextW(const char *t) { U8W_(t, phSetText(w_)); }
static void uSelW(int *a, int *b) { int x = 0, y = 0; phSel(&x, &y); wchar_t *w = phText(); if (!w) { if (a) *a = 0; if (b) *b = 0; return; } if (a) *a = w16ToByte(w, x); if (b) *b = w16ToByte(w, y); free(w); }
static void uSelectW(int a, int b) { wchar_t *w = phText(); if (!w) return; phSelect(byteToW16(w, a < 0 ? 0 : a), byteToW16(w, b < 0 ? 0 : b)); free(w); }
static void uReplaceW(const char *t) { U8W_(t, phReplace(w_)); }
static char U8FILE[MAX_PATH * 3], U8PROJ[MAX_PATH * 3];
static const char *uFileW(void) { WideCharToMultiByte(CP_UTF8, 0, phFile(), -1, U8FILE, (int)sizeof U8FILE, NULL, NULL); return U8FILE; }
static const char *uProjectW(void) { WideCharToMultiByte(CP_UTF8, 0, phProject(), -1, U8PROJ, (int)sizeof U8PROJ, NULL, NULL); return U8PROJ; }
static int uOpenW(const char *p) { wchar_t *w = u8w(p); int r = phOpen(w); free(w); return r; }
static void uCompleteW(const char *lib, const char *label, const char *detail, const char *ins, const char *doc) {
    wchar_t *a = u8w(lib), *b = u8w(label), *c = u8w(detail), *d = u8w(ins), *e = u8w(doc); phComplete(a, b, c, d, e); free(a); free(b); free(c); free(d); free(e);
}
static void uDocW(const char *title, const char *text) { wchar_t *a = u8w(title), *b = u8w(text); phDoc(a, b); free(a); free(b); }
typedef struct { JdhEvFnU fn; void *ud; } PlEvU;
static PlEvU PLEU[64]; static int NPLEU;
static void uOnW(JdhEvFnU fn, void *ud) { if (fn && NPLEU < 64) { PLEU[NPLEU].fn = fn; PLEU[NPLEU].ud = ud; NPLEU++; } }
static void plFireU(int ev, const wchar_t *arg) { if (!NPLEU) return; char *u = w8u(arg); for (int i = 0; i < NPLEU; i++) PLEU[i].fn(ev, u, PLEU[i].ud); free(u); }
static const char *uLangW(void) { static char b[16]; WideCharToMultiByte(CP_UTF8, 0, phLang(), -1, b, (int)sizeof b, NULL, NULL); return b; }
typedef struct { const wchar_t *w; char *u; } TrU8;
static TrU8 *TRU8; static int NTRU8;
static const char *uTrW(const char *id, const char *key) {   /* Dev. 의 글 (wchar_t · 닫힐 때까지 유효) → UTF-8 (한 번 바꾼 것은 둠) */
    if (!key) return ""; if (!id) return key; wchar_t *a = u8w(id), *b = u8w(key); const wchar_t *r = phTr(a, b); free(a); free(b); if (!r) return key;
    for (int i = 0; i < NTRU8; i++) if (TRU8[i].w == r) return TRU8[i].u;
    TrU8 *n = realloc(TRU8, sizeof(TrU8) * (NTRU8 + 1)); if (!n) return key; TRU8 = n; TRU8[NTRU8].w = r; TRU8[NTRU8].u = w8u(r); return TRU8[NTRU8++].u;
}
static int uOptionW(const char *k, const char *l, int def) { wchar_t *a = u8w(k), *b = l ? u8w(l) : NULL; int r = phOption(a, b, def); free(a); free(b); return r; }
static int uOptGetW(const char *k) { wchar_t *a = u8w(k); int r = phOptGet(a); free(a); return r; }
static int uSettingW(const char *l, JdhCmdFn fn, void *ud) { wchar_t *a = u8w(l); int r = phSetting(a, fn, ud); free(a); return r; }
static void uRunEnvW(const char *n, const char *v) { wchar_t *a = u8w(n), *b = v ? u8w(v) : NULL; phRunEnv(a, b); free(a); free(b); }
static int uThemeW(const char *name, int light, const JdhColor ui[9], const JdhColor syn[10]) {
    if (!name || !ui || !syn) return 0; JdhTheme t; ZeroMemory(&t, sizeof t); wchar_t *n = u8w(name); t.name = n; t.light = light; memcpy(t.ui, ui, sizeof t.ui); memcpy(t.syn, syn, sizeof t.syn); int r = phTheme(&t); free(n); return r;
}
static void *uPluginW(const char *id) { wchar_t *a = u8w(id); HMODULE m = phPlugin(a); free(a); return (void *)m; }
static void *uSymW(void *mod, const char *name) { return mod && name ? (void *)GetProcAddress((HMODULE)mod, name) : NULL; }
/* 어디서나 그리기 (cv*) */
struct JdhCanvas { HDC dc; };
typedef struct { HWND h, nat; WNDPROC old; int kind, track; wchar_t hi; JdhDrawFn draw; JdhInputFn input; void *ud; } CvW;   /* nat = cvNative 창 */   /* kind 0 도구 창 · 1 사이드바 · 2 탭 */
static CvW CVW[32]; static int NCVW;
static int cvFind(HWND h) { for (int i = 0; i < NCVW; i++) if (CVW[i].h == h) return i; return -1; }
typedef struct { int font, px; HFONT h; } CvF; static CvF CVF[32]; static int NCVF;   /* cvFont: (글꼴 · px) → HFONT */
static HFONT cvFont(int f) { if (f >= 0x100 && f - 0x100 < NCVF) return CVF[f - 0x100].h; return f == JDH_F_BOLD ? hFontBold : f == JDH_F_CODE ? hFontLog : hFontUI; }
static int cvFontW(int font, int px) {
    if (font >= 0x100) font = JDH_F_UI; if (px < 4) px = 4; if (px > 200) px = 200;
    for (int k = 0; k < NCVF; k++) if (CVF[k].font == font && CVF[k].px == px) return 0x100 + k;
    int k = NCVF < 32 ? NCVF++ : 31; if (CVF[k].h) DeleteObject(CVF[k].h);
    LOGFONTW lf; ZeroMemory(&lf, sizeof lf); GetObjectW(cvFont(font), sizeof lf, &lf); lf.lfHeight = -px; lf.lfWidth = 0;
    CVF[k].font = font; CVF[k].px = px; CVF[k].h = CreateFontIndirectW(&lf); return 0x100 + k;
}
static HDC cvMeasureDC(void) { static HDC m; if (!m) m = CreateCompatibleDC(NULL); return m; }
static int cvMods(void) { return (GetKeyState(VK_SHIFT) < 0 ? JDH_MOD_SHIFT : 0) | (GetKeyState(VK_CONTROL) < 0 ? JDH_MOD_CTRL : 0) | (GetKeyState(VK_MENU) < 0 ? JDH_MOD_ALT : 0); }
static int cvSendW(int i, JdhInput *in) { CvW *c = &CVW[i]; if (!c->input) return 0; RECT r; GetClientRect(c->h, &r); in->w = r.right; in->h = r.bottom; return c->input(in, c->ud); }
static LRESULT CALLBACK CvProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    int i = cvFind(h); if (i < 0) return DefWindowProcW(h, msg, wp, lp);
    CvW *c = &CVW[i]; JdhInput in; ZeroMemory(&in, sizeof in); in.mods = cvMods();
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        if (r.right > 0 && r.bottom > 0) {   /* 두 겹 그리기 (깜박임 없음) */
            HDC m = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc, r.right, r.bottom); HGDIOBJ ob = SelectObject(m, bm);
            HBRUSH b = CreateSolidBrush(c->kind == 2 ? TH.bg : TH.panel); FillRect(m, &r, b); DeleteObject(b); SetBkMode(m, TRANSPARENT);
            struct JdhCanvas cv = { m }; HGDIOBJ of = SelectObject(m, hFontUI); c->draw(&cv, r.right, r.bottom, c->ud); SelectObject(m, of);
            BitBlt(dc, 0, 0, r.right, r.bottom, m, 0, 0, SRCCOPY); SelectObject(m, ob); DeleteObject(bm); DeleteDC(m);
        }
        EndPaint(h, &ps); return 0; }
    case WM_SIZE: in.kind = JDH_IN_SIZE; cvSendW(i, &in); InvalidateRect(h, NULL, FALSE); break;
    case WM_LBUTTONDOWN: case WM_MBUTTONDOWN: case WM_RBUTTONDOWN: case WM_LBUTTONUP: case WM_MBUTTONUP: case WM_RBUTTONUP: {
        int down = msg == WM_LBUTTONDOWN || msg == WM_MBUTTONDOWN || msg == WM_RBUTTONDOWN;
        if (down) { SetFocus(h); SetCapture(h); } else ReleaseCapture();
        in.kind = down ? JDH_IN_DOWN : JDH_IN_UP; in.button = msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP ? 1 : msg == WM_MBUTTONDOWN || msg == WM_MBUTTONUP ? 2 : 3;
        in.x = (short)LOWORD(lp); in.y = (short)HIWORD(lp); if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE); return 0; }
    case WM_MOUSEMOVE:
        if (!c->track) { TRACKMOUSEEVENT t; t.cbSize = sizeof t; t.dwFlags = TME_LEAVE; t.hwndTrack = h; t.dwHoverTime = 0; TrackMouseEvent(&t); c->track = 1; }
        in.kind = JDH_IN_MOVE; in.x = (short)LOWORD(lp); in.y = (short)HIWORD(lp); if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE); return 0;
    case WM_MOUSELEAVE: c->track = 0; in.kind = JDH_IN_LEAVE; if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE); return 0;
    case WM_MOUSEWHEEL: { POINT p; p.x = (short)LOWORD(lp); p.y = (short)HIWORD(lp); ScreenToClient(h, &p);
        in.kind = JDH_IN_WHEEL; in.x = p.x; in.y = p.y; in.wheel = GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA; if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE); return 0; }
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS | DLGC_WANTCHARS;
    case WM_DROPFILES: {   /* 파일을 끌어 놓음 → JDH_IN_DROP (첫 파일) */
        HDROP d = (HDROP)wp; wchar_t p[MAX_PATH * 2]; POINT pt = {0, 0};
        if (DragQueryFileW(d, 0, p, MAX_PATH * 2)) { DragQueryPoint(d, &pt); char *u = w8u(p); in.kind = JDH_IN_DROP; in.x = pt.x; in.y = pt.y; in.text = u; if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE); free(u); }
        DragFinish(d); return 0; }
    case WM_KEYDOWN: {
        static const struct { UINT vk; unsigned k; } KM[] = { { VK_RETURN, JDH_K_ENTER }, { VK_ESCAPE, JDH_K_ESC }, { VK_BACK, JDH_K_BACK }, { VK_DELETE, JDH_K_DELETE }, { VK_TAB, JDH_K_TAB },
            { VK_LEFT, JDH_K_LEFT }, { VK_RIGHT, JDH_K_RIGHT }, { VK_UP, JDH_K_UP }, { VK_DOWN, JDH_K_DOWN }, { VK_HOME, JDH_K_HOME }, { VK_END, JDH_K_END }, { VK_PRIOR, JDH_K_PGUP }, { VK_NEXT, JDH_K_PGDN } };
        unsigned k = 0; for (size_t j = 0; j < sizeof KM / sizeof *KM; j++) if (KM[j].vk == wp) k = KM[j].k;
        if (!k && wp >= VK_F1 && wp <= VK_F12 && wp != VK_F5 && wp != VK_F7 && wp != VK_F8) k = JDH_K_F1 + (unsigned)(wp - VK_F1);
        if (!k || GetKeyState(VK_CONTROL) < 0) break;
        in.kind = JDH_IN_KEY; in.key = k; if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE); return 0; }
    case WM_CHAR: {
        wchar_t ch = (wchar_t)wp; if (ch < 0x20 || GetKeyState(VK_CONTROL) < 0) return 0;
        if (ch >= 0xD800 && ch < 0xDC00) { c->hi = ch; return 0; }   /* 이모지 등: 두 칸 (surrogate) 을 모아 한 글자로 */
        wchar_t t[3] = { 0 }; int n = 0; if (ch >= 0xDC00 && ch < 0xE000) { if (!c->hi) return 0; t[n++] = c->hi; } c->hi = 0; t[n++] = ch;
        char u[8] = { 0 }; WideCharToMultiByte(CP_UTF8, 0, t, n, u, 7, NULL, NULL);
        in.kind = JDH_IN_CHAR; in.text = u; if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE); return 0; }
    }
    return CallWindowProcW(c->old, h, msg, wp, lp);
}
static int cvMake(HWND h, int kind, JdhDrawFn d, JdhInputFn in, void *ud) {
    if (!h || !d || NCVW >= 32) return 0; CvW *c = &CVW[NCVW]; ZeroMemory(c, sizeof *c); c->h = h; c->kind = kind; c->draw = d; c->input = in; c->ud = ud;
    c->old = (WNDPROC)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)CvProc); DragAcceptFiles(h, TRUE); return ++NCVW;
}
static int cvPanelW(const char *t, const char *i, JdhDrawFn d, JdhInputFn in, void *ud) { wchar_t *a = u8w(t), *b = u8w(i && *i ? i : "\xE2\x97\x86"); int r = cvMake(phPanel(a, b), 0, d, in, ud); free(a); free(b); return r; }
static int cvSideW(const char *t, const char *i, JdhDrawFn d, JdhInputFn in, void *ud) { wchar_t *a = u8w(t), *b = u8w(i && *i ? i : "\xE2\x97\xA7"); int r = cvMake(phSide(a, b), 1, d, in, ud); free(a); free(b); return r; }
static int cvTabW(const char *t, JdhDrawFn d, JdhInputFn in, void *ud) { wchar_t *a = u8w(t); int r = cvMake(phTabView(a), 2, d, in, ud); free(a); return r; }
static void cvShowW(int id, int show) {
    if (id < 1 || id > NCVW) return; CvW *c = &CVW[id - 1];
    if (c->kind == 2) { phTabOpen(c->h, show); return; }
    if (c->kind == 1) { phSideOn(c->h, show); return; }
    for (int k = 0; k < NPLP; k++) if (PLP[k].h == c->h) { if (show) { PANON = k; EXPL = 0; BELOWSHOW = 0; } else if (PANON == k) { PANON = -1; EXPL = 1; } layout(); InvalidateRect(hMain, NULL, FALSE); }
}
static void cvMaxW(int id, int on) { if (id >= 1 && id <= NCVW && CVW[id - 1].kind == 1) phSideMax(CVW[id - 1].h, on); }
static int cvShownW(int id) {
    if (id < 1 || id > NCVW) return 0; CvW *c = &CVW[id - 1];
    if (c->kind == 1) return phSideShown(c->h);
    if (c->kind == 2) { int v = CURD >= 0 ? plViewFor(CURD) : -1; return v >= 0 && PLV[v].h == c->h; }
    for (int k = 0; k < NPLP; k++) if (PLP[k].h == c->h) return PANON == k && !EXPL;
    return 0;
}
static LRESULT CALLBACK CvNatProc(HWND h, UINT m, WPARAM wp, LPARAM lp) { if (m == WM_ERASEBKGND) { RECT r; GetClientRect(h, &r); FillRect((HDC)wp, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); return 1; } return DefWindowProcW(h, m, wp, lp); }
static uintptr_t cvNativeW(int id, int x, int y, int w, int h) {   /* 그 cv 창 안의 자식 창 (게임 창을 끼울 곳) */
    if (id < 1 || id > NCVW) return 0; CvW *c = &CVW[id - 1];
    if (!c->nat) { static int reg; HINSTANCE hi = GetModuleHandleW(NULL); if (!reg) { WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = CvNatProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"JBDevCvNative"; RegisterClassExW(&wc); reg = 1; }
        c->nat = CreateWindowExW(0, L"JBDevCvNative", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 10, 10, c->h, NULL, hi, NULL); if (!c->nat) return 0; }
    if (w > 0 && h > 0) { MoveWindow(c->nat, x, y, w, h, TRUE); ShowWindow(c->nat, SW_SHOWNA); } else ShowWindow(c->nat, SW_HIDE);
    return (uintptr_t)c->nat;
}
static void cvRedrawW(int id) { if (id >= 1 && id <= NCVW) InvalidateRect(CVW[id - 1].h, NULL, FALSE); }
static void cvFillW(JdhCanvas *cv, int x, int y, int w, int h, JdhColor col) { if (!cv || w <= 0 || h <= 0) return; RECT r = { x, y, x + w, y + h }; SetDCBrushColor(cv->dc, (COLORREF)col); FillRect(cv->dc, &r, (HBRUSH)GetStockObject(DC_BRUSH)); }
static void cvFrameW(JdhCanvas *cv, int x, int y, int w, int h, JdhColor col) { if (!cv || w <= 0 || h <= 0) return; RECT r = { x, y, x + w, y + h }; SetDCBrushColor(cv->dc, (COLORREF)col); FrameRect(cv->dc, &r, (HBRUSH)GetStockObject(DC_BRUSH)); }
static void cvLineW(JdhCanvas *cv, int x0, int y0, int x1, int y1, JdhColor col) {
    if (!cv) return; HGDIOBJ op = SelectObject(cv->dc, GetStockObject(DC_PEN)); SetDCPenColor(cv->dc, (COLORREF)col); MoveToEx(cv->dc, x0, y0, NULL); LineTo(cv->dc, x1, y1); SetPixel(cv->dc, x1, y1, (COLORREF)col); SelectObject(cv->dc, op);
}
static int cvLineHW(JdhCanvas *cv, int f) { HDC dc = cv ? cv->dc : cvMeasureDC(); HGDIOBJ of = SelectObject(dc, cvFont(f)); TEXTMETRICW tm; GetTextMetricsW(dc, &tm); SelectObject(dc, of); return tm.tmHeight + SC(6); }
static int cvTextW_(JdhCanvas *cv, const char *s, int f) { if (!s) return 0; HDC dc = cv ? cv->dc : cvMeasureDC(); wchar_t *w = u8w(s); HGDIOBJ of = SelectObject(dc, cvFont(f)); SIZE z = { 0, 0 }; GetTextExtentPoint32W(dc, w, (int)wcslen(w), &z); SelectObject(dc, of); free(w); return z.cx; }
static int cvTextDraw(JdhCanvas *cv, int x, int y, const char *s, JdhColor col, int f) {
    if (!cv || !s) return x; wchar_t *w = u8w(s); int n = (int)wcslen(w), lh = cvLineHW(cv, f);
    HGDIOBJ of = SelectObject(cv->dc, cvFont(f)); TEXTMETRICW tm; GetTextMetricsW(cv->dc, &tm); SetTextColor(cv->dc, (COLORREF)col); SetBkMode(cv->dc, TRANSPARENT);
    TextOutW(cv->dc, x, y + (lh - tm.tmHeight) / 2, w, n); SIZE z = { 0, 0 }; GetTextExtentPoint32W(cv->dc, w, n, &z); SelectObject(cv->dc, of); free(w); return x + z.cx;
}
/* 그리기 더 · 타이머 · 메뉴 · 입력 · 클립보드 (OS 공통) */
static HBRUSH cvBr(HDC dc, JdhColor c) { if (c == JDH_NOCOLOR) return (HBRUSH)GetStockObject(NULL_BRUSH); SetDCBrushColor(dc, (COLORREF)c); return (HBRUSH)GetStockObject(DC_BRUSH); }
static HPEN cvPn(HDC dc, JdhColor c) { if (c == JDH_NOCOLOR) return (HPEN)GetStockObject(NULL_PEN); SetDCPenColor(dc, (COLORREF)c); return (HPEN)GetStockObject(DC_PEN); }
static void cvPolyW(JdhCanvas *cv, const int *xy, int n, JdhColor fill, JdhColor edge) {
    if (!cv || !xy || n < 2) return; POINT pt[256]; if (n > 256) n = 256; for (int i = 0; i < n; i++) { pt[i].x = xy[2 * i]; pt[i].y = xy[2 * i + 1]; }
    HGDIOBJ ob = SelectObject(cv->dc, cvBr(cv->dc, fill)), op = SelectObject(cv->dc, cvPn(cv->dc, edge));
    if (n == 2) { MoveToEx(cv->dc, pt[0].x, pt[0].y, NULL); LineTo(cv->dc, pt[1].x, pt[1].y); } else Polygon(cv->dc, pt, n);
    SelectObject(cv->dc, ob); SelectObject(cv->dc, op);
}
static void cvRoundW(JdhCanvas *cv, int x, int y, int w, int h, int r, JdhColor fill, JdhColor edge) {
    if (!cv) return; HGDIOBJ ob = SelectObject(cv->dc, cvBr(cv->dc, fill)), op = SelectObject(cv->dc, cvPn(cv->dc, edge == JDH_NOCOLOR ? fill : edge));
    RoundRect(cv->dc, x, y, x + w, y + h, r * 2, r * 2); SelectObject(cv->dc, ob); SelectObject(cv->dc, op);
}
static void cvEllipseW(JdhCanvas *cv, int x, int y, int w, int h, JdhColor fill, JdhColor edge) {
    if (!cv) return; HGDIOBJ ob = SelectObject(cv->dc, cvBr(cv->dc, fill)), op = SelectObject(cv->dc, cvPn(cv->dc, edge == JDH_NOCOLOR ? fill : edge));
    Ellipse(cv->dc, x, y, x + w, y + h); SelectObject(cv->dc, ob); SelectObject(cv->dc, op);
}
static void cvAlphaW(JdhCanvas *cv, int x, int y, int w, int h, JdhColor col, int a) {
    if (!cv || w <= 0 || h <= 0 || a <= 0) return; if (a >= 255) { cvFillW(cv, x, y, w, h, col); return; }
    static HDC m; static HBITMAP bm; if (!m) { m = CreateCompatibleDC(NULL); bm = CreateCompatibleBitmap(cv->dc, 1, 1); SelectObject(m, bm); }
    SetPixel(m, 0, 0, (COLORREF)col); BLENDFUNCTION bf = { AC_SRC_OVER, 0, (BYTE)a, 0 }; GdiAlphaBlend(cv->dc, x, y, w, h, m, 0, 0, 1, 1, bf);
}
static void cvLineTW(JdhCanvas *cv, int x0, int y0, int x1, int y1, int wd, JdhColor col) {
    if (!cv) return; HPEN p = CreatePen(PS_SOLID, wd < 1 ? 1 : wd, (COLORREF)col); HGDIOBJ op = SelectObject(cv->dc, p); MoveToEx(cv->dc, x0, y0, NULL); LineTo(cv->dc, x1, y1); SelectObject(cv->dc, op); DeleteObject(p);
}
static void cvClipW(JdhCanvas *cv, int x, int y, int w, int h) { if (!cv) return; SelectClipRgn(cv->dc, NULL); if (w >= 0) IntersectClipRect(cv->dc, x, y, x + w, y + h); }
static void cvImageW(JdhCanvas *cv, int x, int y, int w, int h, const uint32_t *px, int pw, int ph) {
    if (!cv || !px || pw <= 0 || ph <= 0) return; BITMAPINFO bi; ZeroMemory(&bi, sizeof bi); bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = pw; bi.bmiHeader.biHeight = -ph; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(cv->dc, COLORONCOLOR); StretchDIBits(cv->dc, x, y, w, h, 0, 0, pw, ph, px, &bi, DIB_RGB_COLORS, SRCCOPY);
}
static int cvScaleW(void) { return SC(100); }
typedef struct { UINT_PTR id; JdhCmdFn fn; void *ud; } CvTm;
static CvTm CVTM[32]; static int NCVTM;
static void CALLBACK cvTimerProc(HWND h, UINT m, UINT_PTR id, DWORD t) { (void)h; (void)m; (void)t; for (int i = 0; i < NCVTM; i++) if (CVTM[i].id == id && CVTM[i].fn) { CVTM[i].fn(CVTM[i].ud); return; } }
static int uTimerW(int ms, JdhCmdFn fn, void *ud) {
    if (!fn) return 0; int k = -1; for (int i = 0; i < NCVTM; i++) if (!CVTM[i].fn) k = i; if (k < 0) { if (NCVTM >= 32) return 0; k = NCVTM++; }
    CVTM[k].fn = fn; CVTM[k].ud = ud; CVTM[k].id = SetTimer(NULL, 0, (UINT)(ms < 10 ? 10 : ms), cvTimerProc); if (!CVTM[k].id) { CVTM[k].fn = NULL; return 0; } return k + 1;
}
static void uTimerStopW(int id) { if (id < 1 || id > NCVTM || !CVTM[id - 1].fn) return; KillTimer(NULL, CVTM[id - 1].id); CVTM[id - 1].fn = NULL; }
static int UMSEL = -1;   /* uMenu 가 열릴 때 미리 선택할 줄 (구분선 포함 위치) — WM_ENTERIDLE 에서 MN_SELECTITEM */
static HMENU UMSUBM[16]; static int UMSUBP[16], NUMSUB; static HMENU UMPEND;   /* 하위 메뉴마다 체크된 줄 · 열린 하위 메뉴 (WM_INITMENUPOPUP) */
static void uMenuW(const char *items, JdhPickFn fn, void *ud) {
    /* 플러그인 메뉴도 Dev. 메뉴와 같은 어두운 그림 (menuNew · 테마 색) · 줄 앞 「✓ 」 = 체크 표시 · 「● 」「■ 」「▶ 」 = 아이콘 칸
     * 줄 앞의 탭 = 바로 위 줄의 하위 메뉴 (열린 메뉴 옆에 붙어 펼쳐짐 · 탭 수 = 깊이 ≤ 3) · 하위 메뉴를 가진 줄은 고를 수 없고 번호도 안 셈 (번호 = 고를 수 있는 줄 순서) */
    if (!items || !fn) return; HMENU m = menuNew(); int k = 0; wchar_t *all = u8w(items); UMSEL = -1; NUMSUB = 0; UMPEND = NULL;
    wchar_t *L[200]; int nl = 0;
    for (wchar_t *ln = all, *nx; ln && nl < 200; ln = nx) { nx = wcschr(ln, L'\n'); if (nx) *nx++ = 0; L[nl++] = ln; }
    HMENU stk[4] = {m, NULL, NULL, NULL}; int posn[4] = {0, 0, 0, 0};
    for (int li = 0; li < nl; li++) {
        wchar_t *ln = L[li]; int d = 0; while (*ln == L'\t' && d < 3) { ln++; d++; } while (d > 0 && !stk[d]) d--;
        int dn = 0; if (li + 1 < nl) { wchar_t *q = L[li + 1]; while (*q == L'\t' && dn < 3) { q++; dn++; } }
        HMENU cur = stk[d]; int pos = posn[d]++;
        for (int z = d + 1; z < 4; z++) stk[z] = NULL;
        if (!wcscmp(ln, L"-")) { menuSep(cur); continue; }
        int chk = 0; wchar_t ic[4] = {0};
        if (!wcsncmp(ln, L"✓ ", 2)) { chk = 1; ln += 2;
            if (d == 0) { if (UMSEL < 0) UMSEL = pos; }
            else { int f = 0; for (int z = 0; z < NUMSUB; z++) if (UMSUBM[z] == cur) f = 1; if (!f && NUMSUB < 16) { UMSUBM[NUMSUB] = cur; UMSUBP[NUMSUB++] = pos; } } }
        else if ((ln[0] == L'●' || ln[0] == L'■' || ln[0] == L'▶') && ln[1] == L' ') { ic[0] = ln[0]; ln += 2; }
        while (*ln == L' ') ln++;
        if (dn > d && d < 3 && NMIT < 96) {   /* 하위 메뉴를 가진 줄 */
            HMENU sm = CreatePopupMenu(); MENUINFO mi; ZeroMemory(&mi, sizeof mi); mi.cbSize = sizeof mi; mi.fMask = MIM_BACKGROUND; mi.hbrBack = brPanel; SetMenuInfo(sm, &mi);
            MItem *it = &MIT[NMIT++]; ZeroMemory(it, sizeof *it); wcsncpy(it->icon, ic, 7); wcsncpy(it->text, ln, 159); it->sub = 1;
            AppendMenuW(cur, MF_OWNERDRAW | MF_POPUP, (UINT_PTR)sm, (LPCWSTR)it); stk[d + 1] = sm; posn[d + 1] = 0; continue; }
        ++k; if (NMIT < 96) menuAdd(cur, k, ic, ln, NULL, chk); else AppendMenuW(cur, MF_STRING, (UINT_PTR)k, ln); }
    free(all); POINT p; GetCursorPos(&p); SetForegroundWindow(hMain);
    int r = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, hMain, NULL); UMSEL = -1; NUMSUB = 0; UMPEND = NULL; DestroyMenu(m); fn(r > 0 ? r - 1 : -1, ud);
}
static void uAskW(const char *title, const char *init, JdhAskFn fn, void *ud) {
    if (!fn) return; wchar_t *t = u8w(title), *i = u8w(init); static wchar_t out[MAX_PATH * 4]; int ok = inputBox(t, i, out); free(t); free(i);
    if (ok) { char *u = w8u(out); fn(u, ud); free(u); } else fn(NULL, ud);
}
static char *uClipGetW(void) {
    if (!OpenClipboard(hMain)) return NULL; char *u = NULL; HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) { const wchar_t *w = (const wchar_t *)GlobalLock(h); if (w) { u = w8u(w); GlobalUnlock(h); } } CloseClipboard(); return u;
}
static int cvKeyFirst(MSG *m) {   /* 누른 cv 창 (포커스) 에 Ctrl · Alt + 글자 · 숫자 → 플러그인 · JDH_EAT 면 Dev. 는 처리하지 않음 */
    if (m->message != WM_KEYDOWN && m->message != WM_SYSKEYDOWN) return 0; int i = cvFind(m->hwnd); if (i < 0) return 0;
    if (GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_MENU) >= 0) return 0;
    WPARAM k = m->wParam; if (!((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9') || k == VK_RETURN)) return 0;   /* + Enter (Ctrl+Enter = 커밋 등) */
    JdhInput in; ZeroMemory(&in, sizeof in); in.kind = JDH_IN_KEY; in.key = k == VK_RETURN ? JDH_K_ENTER : (unsigned)k; in.mods = cvMods(); int r = cvSendW(i, &in);
    if (r & 1) InvalidateRect(CVW[i].h, NULL, FALSE); return (r & JDH_EAT) != 0;
}
static void uPickFileW(int save, const char *title, const char *pat, JdhAskFn fn, void *ud) {
    if (!fn) return; wchar_t file[MAX_PATH * 2] = L"", filt[600] = L"", *t = u8w(title), *p = u8w(pat && *pat ? pat : "*.*");
    { size_t L = 0; int n = swprintf(filt, 300, L"%ls", p); (void)n; L = wcslen(filt) + 1; wcsncpy(filt + L, p, 299); L += wcslen(p) + 1; filt[L] = 0; }   /* "이름\0무늬\0\0" — 이름 = 무늬 */
    OPENFILENAMEW o; ZeroMemory(&o, sizeof o); o.lStructSize = sizeof o; o.hwndOwner = hMain; o.lpstrFilter = filt; o.lpstrFile = file; o.nMaxFile = MAX_PATH * 2; o.lpstrTitle = t;
    o.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    int ok = save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o); free(t); free(p);
    if (ok) { char *u = w8u(file); fn(u, ud); free(u); } else fn(NULL, ud);
}
static void uClipSetW(const char *t) {
    if (!t || !OpenClipboard(hMain)) return; wchar_t *w = u8w(t); size_t n = (wcslen(w) + 1) * sizeof(wchar_t); HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, n);
    if (g) { memcpy(GlobalLock(g), w, n); GlobalUnlock(g); EmptyClipboard(); if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g); } CloseClipboard(); free(w);
}
/* uSpawn (OS 공통): 창 없이 실행 · 출력 모음 (뒤 스레드) · 끝나면 UI 스레드 (50 ms 타이머) 에서 fn */
typedef struct { volatile LONG used, done; HANDLE job, proc; char *out; DWORD n; int code; wchar_t cmd[4096], cwd[MAX_PATH]; JdhSpawnFn fn; void *ud; } WSp;
static WSp WSP[16]; static UINT_PTR WSPTM;
static DWORD WINAPI spThread(LPVOID a) {
    WSp *p = (WSp *)a; SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE}; HANDLE rd = NULL, wr = NULL; p->code = -1;
    if (!CreatePipe(&rd, &wr, &sa, 0)) { p->done = 1; return 0; } SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si; PROCESS_INFORMATION pi; ZeroMemory(&si, sizeof si); si.cb = sizeof si; ZeroMemory(&pi, sizeof pi); si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = wr; si.hStdError = wr;
    p->job = CreateJobObjectW(NULL, NULL); { JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; ZeroMemory(&li, sizeof li); li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(p->job, JobObjectExtendedLimitInformation, &li, sizeof li); }
    if (CreateProcessW(NULL, p->cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, p->cwd[0] ? p->cwd : NULL, &si, &pi)) {
        AssignProcessToJobObject(p->job, pi.hProcess); p->proc = pi.hProcess; ResumeThread(pi.hThread); CloseHandle(pi.hThread); CloseHandle(wr); wr = NULL;
        char b[4096]; DWORD n;
        for (;;) {   /* 프로그램이 끝나면 끝 — 그 프로그램이 띄운 것 (git 로그인 때의 브라우저 등) 이 출력 관을 물려받아 열어 두어도 기다리지 않음 */
            int dead = WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0; DWORD av = 0; if (!PeekNamedPipe(rd, NULL, 0, NULL, &av, NULL)) { WaitForSingleObject(pi.hProcess, INFINITE); break; }
            if (!av) { if (dead) break; WaitForSingleObject(pi.hProcess, 20); continue; }
            if (!ReadFile(rd, b, av < sizeof b ? av : sizeof b, &n, NULL) || !n) { WaitForSingleObject(pi.hProcess, INFINITE); break; }
            if (p->n + n > 65536) { DWORD keep = 65536 - n; memmove(p->out, p->out + p->n - keep, keep); p->n = keep; } memcpy(p->out + p->n, b, n); p->n += n;
        }
        DWORD c = 1; GetExitCodeProcess(pi.hProcess, &c); p->code = (int)c;
        if (p->code != -2) { JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; ZeroMemory(&li, sizeof li); SetInformationJobObject(p->job, JobObjectExtendedLimitInformation, &li, sizeof li); }   /* 스스로 끝남 — 남은 것 (브라우저) 은 같이 닫지 않음 */
    }
    if (wr) CloseHandle(wr); CloseHandle(rd); p->out[p->n] = 0; p->done = 1; return 0;
}
static void CALLBACK spPoll(HWND h, UINT m, UINT_PTR id, DWORD t) {
    (void)h; (void)m; (void)id; (void)t; int any = 0;
    for (int i = 0; i < 16; i++) { WSp *p = &WSP[i]; if (!p->used) continue; any = 1; if (!p->done) continue;
        if (p->proc) CloseHandle(p->proc); if (p->job) CloseHandle(p->job); JdhSpawnFn fn = p->fn; void *ud = p->ud; int code = p->code; char *o = p->out; p->out = NULL; p->proc = p->job = NULL; p->used = 0;
        if (fn) fn(code, o ? o : "", ud); free(o); }
    if (!any && WSPTM) { KillTimer(NULL, WSPTM); WSPTM = 0; }
}
static int uSpawnW(const char *const *argv, const char *cwd, JdhSpawnFn fn, void *ud) {
    if (!argv || !argv[0]) return 0; int k = -1; for (int i = 0; i < 16; i++) if (!WSP[i].used) { k = i; break; } if (k < 0) return 0;
    WSp *p = &WSP[k]; ZeroMemory(p, sizeof *p); p->out = malloc(65536 + 1); if (!p->out) return 0; size_t L = 0;
    for (int a = 0; argv[a]; a++) { wchar_t *w = u8w(argv[a]); int q = !*w || wcspbrk(w, L" \t\""); L += (size_t)_snwprintf(p->cmd + L, 4095 - L, L"%ls%ls%ls%ls", a ? L" " : L"", q ? L"\"" : L"", w, q ? L"\"" : L""); free(w); if (L >= 4000) break; }
    if (cwd && *cwd) { wchar_t *w = u8w(cwd); wcsncpy(p->cwd, w, MAX_PATH - 1); free(w); }
    AllowSetForegroundWindow(ASFW_ANY);   /* 띄운 프로그램의 창 (git 로그인 등) 이 Dev. 뒤에 숨지 않게 */
    p->fn = fn; p->ud = ud; p->used = 1; HANDLE t = CreateThread(NULL, 0, spThread, p, 0, NULL); if (!t) { free(p->out); p->used = 0; return 0; } CloseHandle(t);
    if (!WSPTM) WSPTM = SetTimer(NULL, 0, 50, spPoll); return k + 1;
}
static void uSpawnKillW(int id) { if (id >= 1 && id <= 16 && WSP[id - 1].used && WSP[id - 1].job) TerminateJobObject(WSP[id - 1].job, (UINT)-2); }
static const char *uJdhPathW(void) { static char u[MAX_PATH * 3]; wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\jdh.exe", BINDIR); p[MAX_PATH - 1] = 0; if (!fileExists(p)) return ""; WideCharToMultiByte(CP_UTF8, 0, p, -1, u, (int)sizeof u, NULL, NULL); return u; }
/* uTreeMark · uStatusSlot · uOpenProject */
static void uTreeMarkW(const char *rel, JdhColor c, const char *badge) {
    if (!rel) { for (int i = 0; i < NTMK; i++) free(TMK[i].path); NTMK = 0; if (hTree) InvalidateRect(hTree, NULL, FALSE); return; }
    wchar_t *wr = u8w(rel); for (wchar_t *q = wr; *q; q++) if (*q == L'/') *q = L'\\';
    wchar_t full[MAX_PATH * 2]; if (wr[0] && wr[1] == L':') _snwprintf(full, MAX_PATH * 2, L"%ls", wr); else _snwprintf(full, MAX_PATH * 2, L"%ls\\%ls", PROJ, wr); full[MAX_PATH * 2 - 1] = 0; free(wr);
    size_t L = wcslen(full); while (L > 3 && full[L - 1] == L'\\') full[--L] = 0;
    int k = -1; for (int i = 0; i < NTMK; i++) if (!_wcsicmp(TMK[i].path, full)) k = i;
    if (c == JDH_NOCOLOR) { if (k >= 0) { free(TMK[k].path); TMK[k] = TMK[--NTMK]; } }
    else {
        if (k < 0) { TMK = realloc(TMK, sizeof(TMark) * (NTMK + 1)); k = NTMK++; TMK[k].path = _wcsdup(full); }
        TMK[k].col = (COLORREF)c; wchar_t *wb = u8w(badge ? badge : ""); wcsncpy(TMK[k].badge, wb, 7); TMK[k].badge[7] = 0; free(wb);
    }
    if (hTree) InvalidateRect(hTree, NULL, FALSE);
}
static void uStatusSlotW(const char *t) { wchar_t *w = u8w(t ? t : ""); wcsncpy(PLSLOT, w, 159); PLSLOT[159] = 0; free(w); if (hPath) InvalidateRect(hPath, NULL, FALSE); }
static int uOpenProjectW(const char *dir) { if (!dir || !*dir) return 0; wchar_t *w = u8w(dir); for (wchar_t *q = w; *q; q++) if (*q == L'/') *q = L'\\'; DWORD a = GetFileAttributesW(w); int ok = a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) && openProject(w); free(w); return ok; }
static const char *uConfigDirW(void) { static char u[MAX_PATH * 3]; wchar_t a[MAX_PATH], p[MAX_PATH]; DWORD n = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH); if (!n || n >= MAX_PATH - 8) return ""; _snwprintf(p, MAX_PATH, L"%ls\\JDH", a); p[MAX_PATH - 1] = 0; CreateDirectoryW(p, NULL); WideCharToMultiByte(CP_UTF8, 0, p, -1, u, (int)sizeof u, NULL, NULL); return u; }
static void plMem(const wchar_t *name, const char *step) {   /* JDH_PLMEM=파일: 플러그인마다 불러오기 · init 앞뒤 메모리 (CI 측정용) */
    static wchar_t f[MAX_PATH]; static int got; if (!got) { got = 1; if (!GetEnvironmentVariableW(L"JDH_PLMEM", f, MAX_PATH)) f[0] = 0; } if (!f[0]) return;
    typedef struct { DWORD cb, PageFaultCount; SIZE_T PeakWorkingSetSize, WorkingSetSize, a, b, c, d, PagefileUsage, PeakPagefileUsage, PrivateUsage; } PMCX;
    static BOOL (WINAPI *gpmi)(HANDLE, void *, DWORD); if (!gpmi) *(FARPROC *)&gpmi = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo");
    PMCX pm; ZeroMemory(&pm, sizeof pm); pm.cb = sizeof pm; if (gpmi) gpmi(GetCurrentProcess(), &pm, sizeof pm);
    FILE *o = _wfopen(f, L"ab"); if (!o) return; char nm[128]; WideCharToMultiByte(CP_UTF8, 0, name, -1, nm, sizeof nm, NULL, NULL); nm[sizeof nm - 1] = 0;
    fprintf(o, "[plmem] %-10s %-6s private=%lu KB ws=%lu KB\n", nm, step, (unsigned long)(pm.PrivateUsage / 1024), (unsigned long)(pm.WorkingSetSize / 1024)); fclose(o);
}
static void plLoadAll(void) {
    plApplyNew();
    plRemovePending();
    plBundled();
    plScan();
    plCrashPaths(); plCrashApply();
    int any = 0; for (int i = 0; i < NPLG; i++) any |= PLG[i].on;
    if (!any) return;
    if (NOPLUG || GetKeyState(VK_SHIFT) < 0) { logLine(L"%ls", T(SAFE ? S_SAFE_HINT : S_PL_SAFE)); if (SAFE) status(L"%ls", T(S_SAFE_HINT)); return; }
    HOST.api = JDH_PLUGIN_API; HOST.version = JDH_VER_W; HOST.main = hMain; HOST.edit = hEdit; HOST.logView = hLog; HOST.tree = hTree;
    HOST.log = phLog; HOST.status = phStatus; HOST.command = phCommand; HOST.text = phText; HOST.setText = phSetText; HOST.selection = phSel; HOST.select = phSelect; HOST.replace = phReplace;
    HOST.file = phFile; HOST.project = phProject; HOST.open = phOpen; HOST.complete = phComplete; HOST.doc = phDoc; HOST.panel = phPanel; HOST.on = phOn; HOST.free = phFree; HOST.color = phColor;
    HOST.theme = phTheme; HOST.view = phView; HOST.viewOn = phViewOn; HOST.hide = phHide; HOST.button = phButton; HOST.menuHide = phMenuHide; HOST.key = phKey; HOST.paint = phPaint; HOST.relayout = phRelayout; HOST.tabView = phTabView; HOST.tabOpen = phTabOpen;   /* API 2 */
    HOST.runEnv = phRunEnv; HOST.run = phRun; HOST.stop = phStop; HOST.running = phRunning; HOST.plugin = phPlugin;   /* 실행 · 위계 */
    HOST.side = phSide; HOST.sideOn = phSideOn; HOST.sideShown = phSideShown;   /* 오른쪽 사이드바 */
    HOST.option = phOption; HOST.optGet = phOptGet; HOST.sideMax = phSideMax;
    HOST.lang = phLang; HOST.tr = phTr; HOST.setting = phSetting;
    HOST.uLog = uLogW; HOST.uStatus = uStatusW; HOST.uCommand = uCommandW; HOST.uButton = uButtonW; HOST.uText = uTextW; HOST.uSetText = uSetTextW; HOST.uSelection = uSelW; HOST.uSelect = uSelectW; HOST.uReplace = uReplaceW;   /* OS 공통 */
    HOST.uFile = uFileW; HOST.uProject = uProjectW; HOST.uOpen = uOpenW; HOST.uComplete = uCompleteW; HOST.uDoc = uDocW; HOST.uOn = uOnW; HOST.uLang = uLangW; HOST.uTr = uTrW;
    HOST.uOption = uOptionW; HOST.uOptGet = uOptGetW; HOST.uSetting = uSettingW; HOST.uRunEnv = uRunEnvW; HOST.uTheme = uThemeW; HOST.uPlugin = uPluginW; HOST.uSym = uSymW;
    HOST.cvPanel = cvPanelW; HOST.cvSide = cvSideW; HOST.cvTab = cvTabW; HOST.cvShow = cvShowW; HOST.cvRedraw = cvRedrawW;
    HOST.cvFill = cvFillW; HOST.cvFrame = cvFrameW; HOST.cvLine = cvLineW; HOST.cvText = cvTextDraw; HOST.cvTextW = cvTextW_; HOST.cvLineH = cvLineHW;
    HOST.cvPoly = cvPolyW; HOST.cvRound = cvRoundW; HOST.cvEllipse = cvEllipseW; HOST.cvAlpha = cvAlphaW; HOST.cvLineT = cvLineTW; HOST.cvClip = cvClipW; HOST.cvImage = cvImageW; HOST.cvScale = cvScaleW; HOST.uSpawn = uSpawnW; HOST.uSpawnKill = uSpawnKillW; HOST.uJdhPath = uJdhPathW; HOST.uTreeMark = uTreeMarkW; HOST.uStatusSlot = uStatusSlotW; HOST.uOpenProject = uOpenProjectW; HOST.uConfigDir = uConfigDirW; HOST.cvNative = cvNativeW; HOST.cvMax = cvMaxW; HOST.cvShown = cvShownW; HOST.cvFont = cvFontW;
    HOST.uTimer = uTimerW; HOST.uTimerStop = uTimerStopW; HOST.uMenu = uMenuW; HOST.uAsk = uAskW; HOST.uClipGet = uClipGetW; HOST.uClipSet = uClipSetW; HOST.uPickFile = uPickFileW;
    HOST.below = phBelow; HOST.belowOn = phBelowOn;   /* 폴더 아래 창 */   /* 언어 파일 */   /* 표시 설정 · 사이드바 전체화면 */
    plPrevFilter = SetUnhandledExceptionFilter(plCrashFilter);   /* 플러그인이 멈추게 하면 다음에 열 때 끔 */
    for (int i = 0; i < NPLG; i++) {
        Plug *p = &PLG[i]; if (!p->on) continue;
        if (p->verBad) { logLine(T(S_PL_SKIPVER), p->name, JDH_VER_W, p->range); continue; }   /* 지원 Dev. 판 밖 */
        if (p->parent[0]) { int q = plFind(p->parent); if (q < 0 || !PLG[q].mod) { logLine(T(S_PL_NOPARENT), p->name, p->parent); continue; } }   /* 위계: 부모가 먼저 (plOrder 차례) 불러와져야 */
        plMem(p->name, "before"); plMarkName(PLLOAD_P, p->name, 0);   /* 불러오는 중 — 여기서 멈추면 다음에 열 때 끔 */
        p->mod = LoadLibraryExW(p->path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);   /* 플러그인 폴더의 다른 DLL 도 찾음 */
        if (!p->mod) { DeleteFileW(PLLOAD_P); logLine(T(S_PL_FAIL), p->name, L"LoadLibrary"); continue; }
        int (*init)(const JdhHost *) = (int (*)(const JdhHost *))(void *)GetProcAddress(p->mod, "jdh_plugin_init");
        if (!init) { DeleteFileW(PLLOAD_P); logLine(T(S_PL_FAIL), p->name, L"jdh_plugin_init"); FreeLibrary(p->mod); p->mod = NULL; continue; }
        plMem(p->name, "loaded"); int okInit = init(&HOST); DeleteFileW(PLLOAD_P); plMem(p->name, "init");
        if (!okInit) { logLine(T(S_PL_FAIL), p->name, L"init = 0"); FreeLibrary(p->mod); p->mod = NULL; continue; }
        p->stop = (void (*)(void))(void *)GetProcAddress(p->mod, "jdh_plugin_stop");
        NPLOAD++; logLine(T(S_PL_LOADED), p->name);
    }
    if (PLDOCS) { findDocs(); treeReload(); }
    if (themeNow() >= 3) applyTheme();   /* 고른 플러그인 테마 (안전 모드 · 꺼짐이면 원래 테마 그대로) */
}
static void plStopAll(void) { plFire(JDH_EV_CLOSE, L""); for (int i = 0; i < NPLG; i++) if (PLG[i].mod && PLG[i].stop) PLG[i].stop(); }
/* 복구 설치: 플러그인을 모두 지우고 jdh update --repair 로 프로그램을 다시 깔고 Dev. 를 다시 엶 */
static int rpCmd(HWND d, int id, int code) {
    (void)d; (void)code;
    if (id == ID_D_FIRST + 40) { ShellExecuteW(NULL, L"open", L"https://github.com/yeongdukdaegae/jbh/issues", NULL, NULL, SW_SHOWNORMAL); return 0; }
    return id == IDOK || id == IDCANCEL;
}
static void plDelTree(const wchar_t *dir) {
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f); if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\%ls", dir, f.cFileName); p[MAX_PATH - 1] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { plDelTree(p); RemoveDirectoryW(p); } else { SetFileAttributesW(p, FILE_ATTRIBUTE_NORMAL); DeleteFileW(p); }
    } while (FindNextFileW(h, &f));
    FindClose(h);
}
/* ----- 업데이트 창: 묻기 → 진행 막대 → 다시 열기 (실패하면 까닭 + 다시 시도) · 시작할 때 (주 창이 아직 없음) 와 복구 설치가 씀 ----- */
#define WM_UPD_LINE (WM_APP + 60)   /* jdh 가 찍은 한 줄 (lParam = char* · 받은 쪽이 free) */
#define WM_UPD_END (WM_APP + 61)    /* jdh 가 끝남 (wParam = 종료 코드) */
enum { U_ASK, U_RUN, U_OK, U_FAIL };
enum { UT_CONN, UT_CHECK, UT_GET, UT_VERIFY, UT_APPLY, UT_DONE };
typedef struct {
    int mode, repair, stage, done, result, going, gen, nojdh; wchar_t ver[24], detail[300]; unsigned long long cur, all;
    HANDLE proc, in; DWORD t0; HWND b1, b2, b3;
} UpdWin;
typedef struct { HWND h; HANDLE rd, proc; int gen; } UpdRd;
static int UPDREP; static wchar_t UPDSHOT[MAX_PATH];   /* 시험 (--updshot): 저절로 진행하며 단계마다 그림을 남김 */
static void uiBase(void); static void saveShotOf(HWND hw, const wchar_t *path);
static void updShot(HWND h, const wchar_t *tag) {
    if (!UPDSHOT[0]) return;
    wchar_t p[MAX_PATH + 32]; _snwprintf(p, MAX_PATH + 32, L"%ls-%ls.bmp", UPDSHOT, tag); p[MAX_PATH + 31] = 0;
    RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN); saveShotOf(h, p);
}
static DWORD WINAPI updReader(LPVOID a) {
    UpdRd *r = a; char b[1024], ln[600]; int n = 0; DWORD got;
    while (ReadFile(r->rd, b, sizeof b, &got, NULL) && got) for (DWORD i = 0; i < got; i++) {
        if (b[i] != '\n' && b[i] != '\r') { if (n < (int)sizeof ln - 1) ln[n++] = b[i]; continue; }
        if (n) { ln[n] = 0; char *c = _strdup(ln); if (!PostMessageW(r->h, WM_UPD_LINE, (WPARAM)r->gen, (LPARAM)c)) free(c); n = 0; }
    }
    WaitForSingleObject(r->proc, INFINITE); DWORD code = 1; GetExitCodeProcess(r->proc, &code);
    PostMessageW(r->h, WM_UPD_END, (WPARAM)code, (LPARAM)r->gen);
    CloseHandle(r->rd); CloseHandle(r->proc); free(r); return 0;
}
static void updMode(HWND h, UpdWin *u, int mode) {
    u->mode = mode;
    if (mode == U_ASK) { SetWindowTextW(u->b1, T(S_UPD_GO)); SetWindowTextW(u->b2, T(S_UPD_LATER)); SetWindowTextW(u->b3, T(S_UPD_SKIP)); }
    else if (mode == U_FAIL) { SetWindowTextW(u->b1, T(S_UPD_RETRY)); SetWindowTextW(u->b2, T(u->repair ? S_UPD_CLOSE : S_UPD_OLD)); }
    else SetWindowTextW(u->b2, T(S_CANCELB));
    ShowWindow(u->b1, mode == U_ASK || mode == U_FAIL ? SW_SHOW : SW_HIDE); ShowWindow(u->b3, mode == U_ASK ? SW_SHOW : SW_HIDE); ShowWindow(u->b2, mode == U_OK ? SW_HIDE : SW_SHOW);
    { RECT c, b; GetClientRect(h, &c); GetWindowRect(u->b2, &b); int w = b.right - b.left, by = c.bottom - SC(20) - (b.bottom - b.top), one = mode == U_RUN; SetWindowPos(u->b2, NULL, c.right - SC(24) - w - (one ? 0 : SC(118)), by, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); }   /* 취소 하나뿐이면 오른쪽 끝 */
    EnableWindow(u->b2, TRUE); SetFocus(mode == U_ASK || mode == U_FAIL ? u->b1 : h); InvalidateRect(h, NULL, TRUE);
}
static void updFail(HWND h, UpdWin *u) { KillTimer(h, 1); updMode(h, u, U_FAIL); updShot(h, L"fail"); if (UPDSHOT[0]) SetTimer(h, 3, 700, NULL); }
static void updStart(HWND h, UpdWin *u) {
    wchar_t exe[MAX_PATH], cmd[MAX_PATH + 64]; HANDLE rd = NULL, wr = NULL, ir = NULL, iw = NULL;
    u->stage = UT_CONN; u->cur = u->all = 0; u->going = u->nojdh = 0; u->detail[0] = 0; u->gen++; u->t0 = GetTickCount();
    _snwprintf(exe, MAX_PATH, L"%ls\\jdh.exe", BINDIR); exe[MAX_PATH - 1] = 0;
    _snwprintf(cmd, MAX_PATH + 64, L"\"%ls\" update --yes --progress%ls", exe, u->repair ? L" --repair" : L""); cmd[MAX_PATH + 63] = 0;
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE}; STARTUPINFOW si; PROCESS_INFORMATION pi; ZeroMemory(&si, sizeof si); si.cb = sizeof si; ZeroMemory(&pi, sizeof pi);
    int ok = CreatePipe(&rd, &wr, &sa, 0) && CreatePipe(&ir, &iw, &sa, 0);
    if (ok) {
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0); SetHandleInformation(iw, HANDLE_FLAG_INHERIT, 0);
        si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = wr; si.hStdInput = ir;
        envGuard(); ok = CreateProcessW(exe, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    }
    if (wr) CloseHandle(wr); if (ir) CloseHandle(ir);
    if (!ok) { if (rd) CloseHandle(rd); if (iw) CloseHandle(iw); u->nojdh = 1; updFail(h, u); return; }
    CloseHandle(pi.hThread); u->proc = pi.hProcess; u->in = iw;
    UpdRd *r = malloc(sizeof *r); r->h = h; r->rd = rd; r->gen = u->gen;
    DuplicateHandle(GetCurrentProcess(), pi.hProcess, GetCurrentProcess(), &r->proc, 0, FALSE, DUPLICATE_SAME_ACCESS);
    CloseHandle(CreateThread(NULL, 0, updReader, r, 0, NULL));
    updMode(h, u, U_RUN); SetTimer(h, 1, 30, NULL);
}
static void updDrop(UpdWin *u) { if (u->in) CloseHandle(u->in); if (u->proc) CloseHandle(u->proc); u->in = u->proc = NULL; }
static void updCancel(UpdWin *u) {   /* 바꾸기 (apply) 전에만: 받던 것을 버림 — 설치된 파일은 그대로 */
    u->gen++; TerminateProcess(u->proc, 1); WaitForSingleObject(u->proc, 3000); updDrop(u);
    wchar_t st[MAX_PATH]; _snwprintf(st, MAX_PATH, L"%ls\\..\\.jdh-update", BINDIR); st[MAX_PATH - 1] = 0;
    if (dirExists(st)) { plDelTree(st); RemoveDirectoryW(st); }
}
static void updLine(HWND h, UpdWin *u, const char *l) {
    char st[16]; unsigned long long a, b;
    if (sscanf(l, "@P %15s %llu %llu", st, &a, &b) == 3) {
        static const char *const N[] = {"", "check", "get", "verify", "apply", "done"};
        if (!strcmp(st, "ready")) { DWORD w; u->going = 1; EnableWindow(u->b2, FALSE); WriteFile(u->in, "go\n", 3, &w, NULL); return; }
        for (int i = 1; i < 6; i++) if (!strcmp(st, N[i])) { int was = u->stage; u->stage = i; u->cur = a; u->all = b; if (i == UT_GET && b && a * 2 >= b && was == UT_GET && UPDSHOT[0]) { static int once; if (!once) { once = 1; updShot(h, L"get"); } } }
        InvalidateRect(h, NULL, FALSE);
    } else if (!strncmp(l, "\xE2\x9C\x96 ", 4)) { MultiByteToWideChar(CP_UTF8, 0, l + 4, -1, u->detail, 299); u->detail[299] = 0; }   /* ✖ 까닭 */
}
static void updPaint(HWND h, UpdWin *u) {
    PAINTSTRUCT ps; HDC wd = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); int W = r.right, H = r.bottom, M = SC(24), x = M + SC(44) + SC(16);
    HDC dc = CreateCompatibleDC(wd); HBITMAP bm = CreateCompatibleBitmap(wd, W, H); HGDIOBJ ob = SelectObject(dc, bm);
    fillRect(dc, 0, 0, W, H, TH.panel);
    static HICON ic; if (!ic) ic = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, SC(44), SC(44), 0);
    if (ic) DrawIconEx(dc, M, M, ic, SC(44), SC(44), 0, NULL, DI_NORMAL);
    int ti = u->mode == U_ASK ? S_UPD_NEW : u->mode == U_FAIL ? (u->repair ? S_UPD_RFAIL : S_UPD_FAIL) : u->repair ? S_UPD_RDOING : S_UPD_DOING;
    textAt(dc, hFontBrand, TH.text, x, M - SC(2), W - x - M, SC(26), T(ti), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    wchar_t v[80]; if (u->ver[0]) _snwprintf(v, 80, L"%ls  →  %ls", JDH_VER_W, u->ver); else _snwprintf(v, 80, L"%ls", JDH_VER_W); v[79] = 0;
    textAt(dc, hFontUI, TH.dim, x, M + SC(24), W - x - M, SC(22), v, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    int y = M + SC(44) + SC(20), w = W - 2 * M;
    if (u->mode == U_ASK) textAt(dc, hFontUI, TH.text, M, y, w, SC(60), T(S_UPD_ASK), DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    else if (u->mode == U_FAIL) {
        int e = u->nojdh ? S_NOJDH : u->stage == UT_APPLY ? S_UPD_EBUSY : u->stage == UT_VERIFY ? S_UPD_EHASH : S_UPD_ENET, th = textH(hFontUI, w, T(e));
        textAt(dc, hFontUI, TH.text, M, y, w, th, T(e), DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        if (LANG == L_KO && u->detail[0]) textAt(dc, hFontSmall, TH.dim, M, y + th + SC(4), w, SC(68) - th, u->detail, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS | DT_EDITCONTROL);   /* jdh 의 까닭은 한국어뿐 */
    } else {
        static const int N[] = {S_UPD_CONN, S_UPD_CHK, S_UPD_GET, S_UPD_VERIFY, S_UPD_APPLY, S_UPD_OK};
        int known = u->stage != UT_CONN, by = y + SC(30), bh = SC(8); wchar_t t[80] = L"";
        double f = u->stage == UT_DONE || !u->all ? 1 : (double)u->cur / (double)u->all; if (f > 1) f = 1;
        textAt(dc, hFontUI, TH.text, M, y, w - SC(140), SC(22), T(N[u->stage]), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (u->stage == UT_GET) _snwprintf(t, 80, L"%.1f / %.1f MB   %d%%", u->cur / 1048576.0, u->all / 1048576.0, (int)(f * 100)); else if (known) _snwprintf(t, 80, L"%d%%", (int)(f * 100));
        textAt(dc, hFontUI, TH.dim, M, y, w, SC(22), t, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        roundRect(dc, M, by, w, bh, bh, TH.panel2, TH.panel2);
        if (known) { int fw = (int)(w * f); if (fw > 0) roundRect(dc, M, by, fw < bh ? bh : fw, bh, bh, TH.accent, TH.accent); }
        else { int bw = w / 4, p = (int)((GetTickCount() - u->t0) / 4 % (DWORD)(w + bw)) - bw, l = p < 0 ? 0 : p, e = p + bw > w ? w : p + bw; if (e - l >= bh) roundRect(dc, M + l, by, e - l, bh, bh, TH.accent, TH.accent); }   /* 아직 얼마인지 모름: 흐르는 막대 */
    }
    BitBlt(wd, 0, 0, W, H, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc); EndPaint(h, &ps);
}
static LRESULT CALLBACK UpdProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    UpdWin *u = (UpdWin *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (!u) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
    case WM_PAINT: updPaint(h, u); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_DRAWITEM: drawBtn((DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_TIMER:
        if (wp == 3) { KillTimer(h, 3); u->done = 1; u->result = 0; }   /* 시험 */
        else if (wp == 2) { KillTimer(h, 2); u->done = 1; u->result = 1; }
        else if (u->mode == U_RUN && u->stage == UT_CONN) InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_UPD_LINE: { char *l = (char *)lp; if ((int)wp == u->gen) updLine(h, u, l); free(l); return 0; }
    case WM_UPD_END:
        if ((int)lp != u->gen) return 0;
        updDrop(u); KillTimer(h, 1);
        if (wp) { updFail(h, u); return 0; }
        u->stage = UT_DONE; updMode(h, u, U_OK); updShot(h, L"done"); SetTimer(h, 2, 700, NULL); return 0;
    case WM_CLOSE: wp = IDCANCEL;   /* 아래로 이어짐 */
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDOK && (u->mode == U_ASK || u->mode == U_FAIL)) { updStart(h, u); return 0; }
        if (id == IDIGNORE && u->mode == U_ASK) { u->done = 1; u->result = 2; return 0; }
        if (id == IDCANCEL) {
            if (u->mode == U_OK || (u->mode == U_RUN && u->going)) return 0;   /* 바꾸는 중에는 닫지 않음 */
            if (u->mode == U_RUN) { KillTimer(h, 1); updCancel(u); }
            u->done = 1; u->result = 0;
        }
        return 0; }
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static int updWindow(const char *ver, int repair) {
    static int reg; HINSTANCE hi = GetModuleHandleW(NULL); UpdWin u; ZeroMemory(&u, sizeof u); u.repair = repair; uiBase();
    MultiByteToWideChar(CP_UTF8, 0, ver, -1, u.ver, 23);
    if (!reg) { WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = UpdProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); wc.lpszClassName = L"JBDevUpdate"; RegisterClassExW(&wc); reg = 1; }
    HWND own = GetActiveWindow(); int ownOn = own && IsWindowEnabled(own);
    int W = SC(480), H = SC(214), M = SC(24), bh = SC(32), by = H - SC(20) - bh; DWORD sty = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    RECT rr = {0, 0, W, H}, r; AdjustWindowRectEx(&rr, sty, FALSE, 0); int ww = rr.right - rr.left, hh = rr.bottom - rr.top;
    if (own) GetWindowRect(own, &r); else SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    HWND h = CreateWindowExW(own ? 0 : WS_EX_APPWINDOW, L"JBDevUpdate", T(repair ? S_REPAIR : S_UPD_T), sty, r.left + (r.right - r.left - ww) / 2, r.top + (r.bottom - r.top - hh) / 2, ww, hh, own, NULL, hi, NULL);
    if (!h) return 0;
    u.b3 = dlgButton(h, IDIGNORE, M, by, SC(150), bh, L"", BS_J_GHOST);
    u.b2 = dlgButton(h, IDCANCEL, W - M - SC(110) - SC(8) - SC(160), by, SC(160), bh, L"", BS_J_PLAIN);
    u.b1 = dlgButton(h, IDOK, W - M - SC(110), by, SC(110), bh, L"", BS_J_PRIMARY);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&u); darkTitle(h); if (ownOn) EnableWindow(own, FALSE);
    updMode(h, &u, U_ASK); if (repair) updStart(h, &u);
    ShowWindow(h, SW_SHOW); SetForegroundWindow(h); UpdateWindow(h);
    if (UPDSHOT[0] && !repair) { updShot(h, L"ask"); PostMessageW(h, WM_COMMAND, IDOK, 0); }
    MSG m;
    while (!u.done && GetMessageW(&m, NULL, 0, 0)) if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    updDrop(&u); if (ownOn) EnableWindow(own, TRUE);
    SetWindowLongPtrW(h, GWLP_USERDATA, 0); DestroyWindow(h); if (own) SetForegroundWindow(own);
    return u.result;
}
static int cmdRepair(void) {   /* 설정 창에서: 1 = Dev. 를 닫고 다시 엶 */
    DlgCtx c = {0, 0, rpCmd}; int W = SC(520), M = SC(20);
    HWND d = dlgNew(T(S_REPAIR), W, SC(260), &c);
    dlgLabel(d, M, SC(18), W - 2 * M, SC(26), T(S_REPAIR_WARN), 0);
    dlgLabel(d, M, SC(50), W - 2 * M, SC(110), T(S_REPAIR_MSG), 1);
    dlgButton(d, ID_D_FIRST + 40, M, SC(170), SC(120), SC(30), T(S_BUGREP), BS_J_PLAIN);
    dlgButton(d, IDCANCEL, W - M - SC(120) - SC(8) - SC(88), SC(170), SC(88), SC(30), T(S_CANCELB), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(120), SC(170), SC(120), SC(30), T(S_REPAIR_GO), BS_J_PRIMARY);
    dlgFit(d, SC(170) + SC(30) + SC(16));
    if (dlgRun(d, &c, NULL) != IDOK) return 0;
    if (updWindow("", 1) != 1) return 0;   /* 취소 · 실패: 플러그인도 그대로 */
    wchar_t dir[MAX_PATH], lp[MAX_PATH]; plDir(dir); plListPath(lp);
    if (dir[0]) plDelTree(dir); if (lp[0]) DeleteFileW(lp);
    return 1;
}

static void acLoad(void) { acLoad0(); plAcAppend(); }
#define ID_PL_FIRST 800   /* ☰ 메뉴의 플러그인 명령 (800 ~ 863) */
/* ☰ 메뉴 */
static void mainMenu(void) {
    RECT br; GetWindowRect(hBtn[B_MENU], &br);
    HMENU m = menuNew(); int p = PROJ[0] != 0, run = childProc != NULL;
#define MADD(k, id, ic, tx, ky, ck) if (!MHIDE[k]) menuAdd(m, id, ic, tx, ky, ck)   /* API 2 menuHide */
    MADD(JDH_M_NEWFILE, ID_C_NEWFILE, L"+", T(S_NEWFILE), NULL, 0);
    MADD(JDH_M_NEWPROJECT, ID_C_NEWP, L"", T(S_NEWP), NULL, 0);
    MADD(JDH_M_OPEN, ID_C_OPEN, L"", T(S_OPEN), L"Ctrl+O", 0);
    MADD(JDH_M_SAVE, ID_C_SAVE, L"", T(S_SAVE), L"Ctrl+S", 0);
    MADD(JDH_M_CLOSEPROJECT, ID_C_CLOSEP, L"", T(S_CLOSEPROJ), NULL, 0);
    if (!MHIDE[JDH_M_CHECK] || !MHIDE[JDH_M_HTML] || !MHIDE[JDH_M_EXE] || !MHIDE[JDH_M_APK] || !MHIDE[JDH_M_CONSOLE]) menuSep(m);
    MADD(JDH_M_CHECK, ID_C_CHECK, L"✓", T(S_CHECK), L"F7", 0);
    MADD(JDH_M_HTML, ID_C_HTML, L"", T(S_M_HTML), NULL, 0);
    MADD(JDH_M_EXE, ID_C_EXE, L"", T(S_M_EXE), NULL, 0);
    MADD(JDH_M_APK, ID_C_APK, L"", T(S_M_APK), NULL, 0);
    MADD(JDH_M_CONSOLE, ID_C_CONSOLE, L"", T(S_M_CONSOLE), NULL, 0);
    if (!MHIDE[JDH_M_RUNASK] || !MHIDE[JDH_M_PORT] || !MHIDE[JDH_M_SETTINGS] || !MHIDE[JDH_M_EXPLORE]) menuSep(m);
    MADD(JDH_M_RUNASK, ID_C_RUNASK, L"", T(S_RUNASK), NULL, CFG.askRun);
    MADD(JDH_M_PORT, ID_C_PORT, L"", T(S_PB_MENU), NULL, 0);
    MADD(JDH_M_SETTINGS, ID_C_SETTINGS, L"⚙", T(S_SETTINGS), NULL, 0);
    MADD(JDH_M_EXPLORE, ID_C_EXPLORE, L"", T(S_EXPLORE), NULL, 0);
#undef MADD
    if (NPLC) { menuSep(m); for (int i = 0; i < NPLC; i++) menuAdd(m, ID_PL_FIRST + i, L"🧩", PLC[i].menu, PLC[i].keys, 0); }   /* 플러그인 명령 */
    if (!p) { EnableMenuItem(m, ID_C_NEWFILE, MF_GRAYED); EnableMenuItem(m, ID_C_SAVE, MF_GRAYED); EnableMenuItem(m, ID_C_EXPLORE, MF_GRAYED); EnableMenuItem(m, ID_C_CLOSEP, MF_GRAYED); }
    if (!p || run) { EnableMenuItem(m, ID_C_CHECK, MF_GRAYED); EnableMenuItem(m, ID_C_HTML, MF_GRAYED); EnableMenuItem(m, ID_C_EXE, MF_GRAYED); EnableMenuItem(m, ID_C_APK, MF_GRAYED); EnableMenuItem(m, ID_C_CONSOLE, MF_GRAYED); }
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_TOPALIGN, br.left, br.bottom + SC(4), 0, hMain, NULL); DestroyMenu(m);
}
/* 프로젝트 위젯 ⌄: 최근 프로젝트 · 새 프로젝트 · 열기 · 닫기 */
static void projMenu(void) {
    RECT br; GetWindowRect(hBtn[B_PROJ], &br); recentLoad();
    HMENU m = menuNew();
    for (int i = 0; i < NRECENT && i < 10; i++) menuAdd(m, ID_R_FIRST + i, L"", baseName(RECENT[i]), NULL, PROJ[0] && !_wcsicmp(RECENT[i], PROJ));
    if (NRECENT) menuSep(m);
    menuAdd(m, ID_C_NEWP, L"+", T(S_NEWP), NULL, 0); menuAdd(m, ID_C_OPEN, L"", T(S_OPEN), L"Ctrl+O", 0);
    if (PROJ[0]) menuAdd(m, ID_C_CLOSEP, L"", T(S_CLOSEPROJ), NULL, 0);
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_TOPALIGN, br.left, br.bottom + SC(4), 0, hMain, NULL); DestroyMenu(m);
}
/* 창 그림을 BMP 로 (시험용) */
static void saveShotOf(HWND hw, const wchar_t *path) {
    RECT r; GetWindowRect(hw, &r); int w = r.right - r.left, h = r.bottom - r.top;
    HDC sc = GetDC(NULL), mdc = CreateCompatibleDC(sc); HBITMAP bm = CreateCompatibleBitmap(sc, w, h); HGDIOBJ old = SelectObject(mdc, bm);
    if (!PrintWindow(hw, mdc, 2)) BitBlt(mdc, 0, 0, w, h, sc, r.left, r.top, SRCCOPY);
    BITMAPINFOHEADER bi; ZeroMemory(&bi, sizeof bi); bi.biSize = sizeof bi; bi.biWidth = w; bi.biHeight = h; bi.biPlanes = 1; bi.biBitCount = 24; bi.biCompression = BI_RGB;
    DWORD row = ((w * 3 + 3) & ~3), sz = row * h; char *px = malloc(sz);
    GetDIBits(mdc, bm, 0, h, px, (BITMAPINFO*)&bi, DIB_RGB_COLORS);
    BITMAPFILEHEADER fh; ZeroMemory(&fh, sizeof fh); fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof bi; fh.bfSize = fh.bfOffBits + sz;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) { DWORD wr; WriteFile(f, &fh, sizeof fh, &wr, NULL); WriteFile(f, &bi, sizeof bi, &wr, NULL); WriteFile(f, px, sz, &wr, NULL); CloseHandle(f); }
    free(px); SelectObject(mdc, old); DeleteObject(bm); DeleteDC(mdc); ReleaseDC(NULL, sc);
}
static void saveShot(const wchar_t *path) { saveShotOf(hMain, path); }
/* CI: 플러그인 단추의 팝업 메뉴 (uMenu = TrackPopupMenu) 까지 — 화면에서 바로 (창 + 오른쪽 · 아래 여유) · 메뉴 안의 타이머에서 찍고 EndMenu */
static wchar_t MENUSHOT[MAX_PATH + 16]; static int MSNEXT;   /* MSNEXT > 0: 찍은 뒤 키로 n 번째 줄을 골라 하위 메뉴를 열고 한 번 더 찍음 (-recsub) */
static void CALLBACK menuShotTimer(HWND hw, UINT m, UINT_PTR id, DWORD t) {
    (void)hw; (void)m; (void)t; KillTimer(NULL, id);
    RECT r; GetWindowRect(hMain, &r); r.right += 120; r.bottom += 40; int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN); if (r.right > sw) r.right = sw; if (r.bottom > sh) r.bottom = sh; if (r.left < 0) r.left = 0; if (r.top < 0) r.top = 0;
    int w = r.right - r.left, h = r.bottom - r.top; HDC sc = GetDC(NULL), mdc = CreateCompatibleDC(sc); HBITMAP bm = CreateCompatibleBitmap(sc, w, h); HGDIOBJ old = SelectObject(mdc, bm);
    BitBlt(mdc, 0, 0, w, h, sc, r.left, r.top, SRCCOPY);
    BITMAPINFOHEADER bi; ZeroMemory(&bi, sizeof bi); bi.biSize = sizeof bi; bi.biWidth = w; bi.biHeight = h; bi.biPlanes = 1; bi.biBitCount = 24; bi.biCompression = BI_RGB;
    DWORD row = ((w * 3 + 3) & ~3), sz = row * h; char *px = malloc(sz); GetDIBits(mdc, bm, 0, h, px, (BITMAPINFO*)&bi, DIB_RGB_COLORS);
    BITMAPFILEHEADER fh; ZeroMemory(&fh, sizeof fh); fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof bi; fh.bfSize = fh.bfOffBits + sz;
    HANDLE f = CreateFileW(MENUSHOT, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) { DWORD wr; WriteFile(f, &fh, sizeof fh, &wr, NULL); WriteFile(f, &bi, sizeof bi, &wr, NULL); WriteFile(f, px, sz, &wr, NULL); CloseHandle(f); }
    free(px); SelectObject(mdc, old); DeleteObject(bm); DeleteDC(mdc); ReleaseDC(NULL, sc);
    if (MSNEXT > 0) {   /* 아래 화살표 n 번 + → (SendInput) → 옆에 붙은 하위 메뉴가 펼쳐짐 → 0.9 초 뒤 찍음 */
        int n = MSNEXT; MSNEXT = 0; INPUT in[40]; int k = 0; ZeroMemory(in, sizeof in);
        for (int i = 0; i < n && k < 36; i++) { in[k].type = INPUT_KEYBOARD; in[k++].ki.wVk = VK_DOWN; in[k].type = INPUT_KEYBOARD; in[k].ki.wVk = VK_DOWN; in[k++].ki.dwFlags = KEYEVENTF_KEYUP; }
        in[k].type = INPUT_KEYBOARD; in[k++].ki.wVk = VK_RIGHT; in[k].type = INPUT_KEYBOARD; in[k].ki.wVk = VK_RIGHT; in[k++].ki.dwFlags = KEYEVENTF_KEYUP;   /* → = 옆에 붙은 하위 메뉴 펼침 */
        size_t L = wcslen(MENUSHOT); if (L > 12 && !wcscmp(MENUSHOT + L - 12, L"-recmenu.bmp")) wcscpy(MENUSHOT + L - 12, L"-recsub.bmp");
        SetTimer(NULL, 0, 900, menuShotTimer); SendInput((UINT)k, in, sizeof(INPUT)); return; }
    EndMenu();
}
/* 시험용: 창을 띄워 그림만 남기고 닫음 (설정 · APK) */
static void shotDialog(HWND d, const wchar_t *suffix) {
    ShowWindow(d, SW_SHOWNOACTIVATE); UpdateWindow(d);
    MSG m; DWORD t0 = GetTickCount(); while (GetTickCount() - t0 < 600) { while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(20); }
    wchar_t p[MAX_PATH + 16]; _snwprintf(p, MAX_PATH + 16, L"%ls-%ls.bmp", SELFOUT, suffix); p[MAX_PATH + 15] = 0; saveShotOf(d, p); DestroyWindow(d);
}
/* 시험용: n ms 동안 메시지를 메인 루프와 같게 처리 */
static void handleMsg(MSG *m);
static void stPump(int ms) { MSG mm; DWORD t0 = GetTickCount(); while (GetTickCount() - t0 < (DWORD)ms) { while (PeekMessageW(&mm, NULL, 0, 0, PM_REMOVE)) handleMsg(&mm); Sleep(10); } }
/* 화면에서 바로 떠 옴 (자동완성 목록 같은 따로 뜬 창까지 같이) */
static void saveScreenOf(HWND hw, const wchar_t *path) {
    RECT r; GetWindowRect(hw, &r); int w = r.right - r.left, h = r.bottom - r.top;
    HDC sc = GetDC(NULL), mdc = CreateCompatibleDC(sc); HBITMAP bm = CreateCompatibleBitmap(sc, w, h); HGDIOBJ old = SelectObject(mdc, bm);
    BitBlt(mdc, 0, 0, w, h, sc, r.left, r.top, SRCCOPY);
    BITMAPINFOHEADER bi; ZeroMemory(&bi, sizeof bi); bi.biSize = sizeof bi; bi.biWidth = w; bi.biHeight = h; bi.biPlanes = 1; bi.biBitCount = 24; bi.biCompression = BI_RGB;
    DWORD row = ((w * 3 + 3) & ~3), sz = row * h; char *px = malloc(sz); GetDIBits(mdc, bm, 0, h, px, (BITMAPINFO*)&bi, DIB_RGB_COLORS);
    BITMAPFILEHEADER fh; ZeroMemory(&fh, sizeof fh); fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof bi; fh.bfSize = fh.bfOffBits + sz;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) { DWORD wr; WriteFile(f, &fh, sizeof fh, &wr, NULL); WriteFile(f, &bi, sizeof bi, &wr, NULL); WriteFile(f, px, sz, &wr, NULL); CloseHandle(f); }
    free(px); SelectObject(mdc, old); DeleteObject(bm); DeleteDC(mdc); ReleaseDC(NULL, sc);
}
/* --emushot (CI): Emulator 플러그인 — 미리보기를 찍을 때까지 → 그림 · ▶ → 게임 창이 탭에 끼워질 때까지 → 그림 · Alt+Space (일시 정지) → 그림 · ■ */
static int logHas(const wchar_t *s) { int n = GetWindowTextLengthW(hLog); wchar_t *b = malloc((n + 1) * sizeof(wchar_t)); GetWindowTextW(hLog, b, n + 1); int r = wcsstr(b, s) != NULL; free(b); return r; }
static void emuShotSave(const wchar_t *nm) {
    wchar_t p[MAX_PATH + 24]; SetForegroundWindow(hMain); stPump(300);
    _snwprintf(p, MAX_PATH + 24, L"%ls-%ls.bmp", SELFOUT, nm); p[MAX_PATH + 23] = 0; saveScreenOf(hMain, p);   /* 화면에서 (다른 프로세스의 게임 창까지) */
    _snwprintf(p, MAX_PATH + 24, L"%ls-%ls-pw.bmp", SELFOUT, nm); p[MAX_PATH + 23] = 0; saveShot(p);
}
static BOOL CALLBACK emuFindCls(HWND h, LPARAM lp) { wchar_t c[32]; GetClassNameW(h, c, 32); if (!wcscmp(c, ((const wchar_t **)lp)[0]) && IsWindowVisible(h)) { ((HWND *)lp)[1] = h; return FALSE; } return TRUE; }
static int emuUi(const char *cmd, char *rep, int cap) {   /* Emulator = OS 공통 칸 (cv 그림) — 단추가 Win32 창이 아니라 플러그인의 emulator_ui 로 누름 */
    typedef int (*EUi)(const char *, char *, int); HMODULE em = phPlugin(L"emulator"); EUi f = em ? (EUi)(void *)GetProcAddress(em, "emulator_ui") : NULL;
    return f ? f(cmd, rep, cap) : 0;
}
static int emuClick(const wchar_t *text) {   /* 플러그인 탭의 단추를 글로 찾아 누름 */
    char u[200], c[220]; WideCharToMultiByte(CP_UTF8, 0, text, -1, u, sizeof u, NULL, NULL); u[sizeof u - 1] = 0; snprintf(c, sizeof c, "click %s", u); return emuUi(c, NULL, 0);
}
static void emuShot(void) {
    logLine(L"[emushot] plugins loaded=%d", NPLOAD);
    ShowWindow(hMain, SW_SHOWNORMAL); SetForegroundWindow(hMain);
    for (int i = 0; i < NDOCS; i++) if (DOCS[i].kind == 3) { if (i != CURD) { docStash(); docShow(i); } break; }   /* 미리보기는 Emulator 탭을 처음 볼 때 찍음 → 먼저 탭을 띄움 */
    DWORD t0 = GetTickCount(); while (!logHas(L"[Emulator] 미리보기") && GetTickCount() - t0 < 300000) stPump(500);
    logLine(L"[emushot] preview=%d (%lu ms)", logHas(L"[Emulator] 미리보기를 찍었습니다"), GetTickCount() - t0);
    stPump(1200); emuShotSave(L"preview");
    cmdRun(); t0 = GetTickCount();
    while (!logHas(L"[Emulator] 게임 화면") && GetTickCount() - t0 < 240000) { stPump(500); if (!childProc && GetTickCount() - t0 > 5000) break; }
    logLine(L"[emushot] run screen=%d running=%d (%lu ms)", logHas(L"[Emulator] 게임 화면"), childProc != NULL, GetTickCount() - t0);
    stPump(2500); emuShotSave(L"run");
    if (GetEnvironmentVariableW(L"JDH_EMULAY", NULL, 0)) {   /* 층 목록 · 장면 보기: 멈춤 → 오브젝트 창 (오브젝트 / 캔버스 층) → 장면 1 (멈춘 장면) → 다시 지금 장면 */
        { MSG m; ZeroMemory(&m, sizeof m); m.hwnd = hMain; m.message = WM_SYSKEYDOWN; m.wParam = VK_SPACE; m.lParam = 0x20000001; handleMsg(&m); }
        stPump(1500); int sh = emuUi("objects", NULL, 0); stPump(1500); emuShotSave(L"layers");
        int s1 = emuUi("scene 1", NULL, 0); stPump(1500); emuShotSave(L"scene");
        int s0 = emuUi("scene 0", NULL, 0); stPump(1200); emuShotSave(L"scene0");
        logLine(L"[emushot] layers pane=%d scene1=%d scene0=%d", sh, s1, s0);
        goto emuEnd;
    }
    { int sh = emuUi("objects", NULL, 0); stPump(1200); emuShotSave(L"objects");   /* 오브젝트 도구 창 (왼쪽 도구 창 줄 — cvPanel) */
      logLine(L"[emushot] objpane shown=%d", sh); }
    { RECT w0; GetWindowRect(hMain, &w0); int fb = emuClick(L"전체화면"); stPump(1500); int hid = HIDEP[JDH_PANE_PROJECT] && HIDEP[JDH_PANE_LOG] && HIDEP[JDH_PANE_TABS], mx = 0; { RECT wr; GetWindowRect(hMain, &wr); MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromWindow(hMain, MONITOR_DEFAULTTONEAREST), &mi); mx = wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top && wr.right >= mi.rcMonitor.right && wr.bottom >= mi.rcMonitor.bottom; } emuShotSave(L"full");   /* Emulator 전체화면 · 게임 화면만 모니터 가득 (머리 단추도 숨김) */
      int fe = emuUi("full", NULL, 0) == 0; stPump(800); RECT w1; GetWindowRect(hMain, &w1);
      logLine(L"[emushot] full btn=%d hidden=%d max=%d end=%d back=%d", fb, hid, mx, fe, !HIDEP[JDH_PANE_PROJECT] && !HIDEP[JDH_PANE_LOG] && w1.right - w1.left == w0.right - w0.left); }
    { MSG m; ZeroMemory(&m, sizeof m); m.hwnd = hMain; m.message = WM_SYSKEYDOWN; m.wParam = VK_SPACE; m.lParam = 0x20000001; handleMsg(&m); }   /* Alt+Space (Dev. 쪽 포커스 · 플러그인 키 훅) */
    stPump(1500); emuShotSave(L"pause");
    /* 지점 저장 (멈춘 채 · 시각이 일시 정지 때와 같아야) → 계속 → 1.5초 뒤 지점 저장 (시각이 늘어야) — CI 가 로그의 시각을 비교 */
    logLine(L"[emushot] savept1=%d", emuClick(L"지점 저장")); stPump(800);
    { MSG m; ZeroMemory(&m, sizeof m); m.hwnd = hMain; m.message = WM_SYSKEYDOWN; m.wParam = VK_SPACE; m.lParam = 0x20000001; handleMsg(&m); }
    stPump(1500); logLine(L"[emushot] savept2=%d", emuClick(L"지점 저장")); stPump(800);
    /* 실행 중에 지점 1 불러오기 (메뉴 항목과 같은 명령) → 앞 실행을 멈추고 다시 실행 → 지점에 도착한 뒤에도 계속 돎 */
    { int lb = emuUi("loadpt 1", NULL, 0);   /* 지점 불러오기 메뉴의 「지점 1」 과 같음 */
      t0 = GetTickCount(); while (!logHas(L"지점에 도착했습니다") && GetTickCount() - t0 < 60000) stPump(300);
      int arr = logHas(L"지점에 도착했습니다"); stPump(1500);
      logLine(L"[emushot] loadpt btn=%d arrive=%d running=%d fail=%d (%lu ms)", lb, arr, childProc != NULL, logHas(L"[Emulator] 실행을 시작하지 못했습니다"), GetTickCount() - t0);
      emuShotSave(L"loadpt"); }
    /* 편집: 「편집」 → 게임 창의 민트 상자 (0, 40) 를 누름 → 오른쪽 칸에 고른 것 · 손잡이 → 그림 · 「편집 끝」 */
    { int eb = emuClick(L"편집"); stPump(1200);
      void *g[2] = {(void *)L"SDL_app", NULL}; EnumChildWindows(hMain, emuFindCls, (LPARAM)g);
      if (g[1]) { RECT r; GetClientRect((HWND)g[1], &r); int mn = r.right < r.bottom ? r.right : r.bottom, x = r.right / 2, y = r.bottom / 2 - 40 * mn / 360;
        PostMessageW((HWND)g[1], WM_MOUSEMOVE, 0, MAKELPARAM(x, y)); stPump(100); PostMessageW((HWND)g[1], WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y)); stPump(100); PostMessageW((HWND)g[1], WM_LBUTTONUP, 0, MAKELPARAM(x, y)); }
      stPump(1200); char sl[700] = ""; emuUi("sel", sl, sizeof sl);
      logLine(L"[emushot] edit btn=%d game=%d sel=%d", eb, g[1] != NULL, strstr(sl, "mint") != NULL); emuShotSave(L"edit");
      logLine(L"[emushot] editoff=%d", emuClick(L"편집 끝")); stPump(500); }
    {   /* 게임 화면 우클릭 = 오버레이 — 진짜 마우스 (SendInput) · 먼저 편집기에 포커스 (게임 창을 활성화하는 첫 클릭이 버려지던 것) → 민트 상자 우클릭 → 빈 곳 우클릭 = 닫기 */
        typedef int (*ECtl)(const char *, char *, int); HMODULE em = phPlugin(L"emulator"); ECtl ec = em ? (ECtl)(void *)GetProcAddress(em, "emulator_ctl") : NULL;
        void *g[2] = {(void *)L"SDL_app", NULL}; EnumChildWindows(hMain, emuFindCls, (LPARAM)g); char st[256] = "-", st2[256] = "-";
        if (g[1] && ec) {
            RECT r; GetClientRect((HWND)g[1], &r); int mn = r.right < r.bottom ? r.right : r.bottom;
            POINT a = {r.right / 2, r.bottom / 2 - 40 * mn / 360}, b = {6, 6}; ClientToScreen((HWND)g[1], &a); ClientToScreen((HWND)g[1], &b);
            for (int k = 0; k < 2; k++) {
                SetForegroundWindow(hMain); SetFocus(hEdit); stPump(300); SetCursorPos(k ? b.x : a.x, k ? b.y : a.y); stPump(150);
                INPUT in[2]; memset(in, 0, sizeof in); in[0].type = in[1].type = INPUT_MOUSE; in[0].mi.dwFlags = MOUSEEVENTF_RIGHTDOWN; in[1].mi.dwFlags = MOUSEEVENTF_RIGHTUP;
                SendInput(1, &in[0], sizeof(INPUT)); stPump(80); SendInput(1, &in[1], sizeof(INPUT)); stPump(1200);
                if (!k) { ec("state", st, sizeof st); emuShotSave(L"ovl"); } else ec("state", st2, sizeof st2);
            }
            for (char *q = st; *q; q++) if (*q == '\t') *q = ' '; for (char *q = st2; *q; q++) if (*q == '\t') *q = ' ';
        }
        logLine(L"[emushot] rclick game=%d state=%hs close=%hs", g[1] != NULL, st, st2); }
    {   /* JDH_EMUSEL=id: 전체화면 + 편집 + 피벗 도구로 그 오브젝트 (묶음이면 부분 관절 점) 를 고른 그림 */
        wchar_t sel[64]; DWORD sl = GetEnvironmentVariableW(L"JDH_EMUSEL", sel, 64);
        typedef int (*ECtl)(const char *, char *, int); HMODULE em = phPlugin(L"emulator"); ECtl ec = em ? (ECtl)(void *)GetProcAddress(em, "emulator_ctl") : NULL;
        if (sl && sl < 64 && ec) { char u[64], c[96], r[512]; WideCharToMultiByte(CP_UTF8, 0, sel, -1, u, 64, NULL, NULL); u[63] = 0;
            int eb = emuClick(L"편집"); stPump(1200);
            int t = ec("tool pivot", r, sizeof r); snprintf(c, sizeof c, "sel %s", u); int sc = ec(c, r, sizeof r) && !strncmp(r, "ok", 2); stPump(1500);
            emuShotSave(L"rig-ed");   /* 에디터 전체 (코드 · 에뮬 탭 · 오른쪽 칸) */
            int fb = emuClick(L"전체화면"); stPump(1500); ec(c, r, sizeof r); stPump(800);
            emuShotSave(L"rig"); logLine(L"[emushot] rig full=%d edit=%d tool=%d sel=%d", fb, eb, t, sc);
            emuClick(L"편집 끝"); stPump(500);
            {   /* 「카메라 벗어나기」 → 왼쪽 끌기로 돌리고 휠로 멀리 → 게임 카메라 = 카메라 아이콘 → 「카메라 맞추기」 */
                int cf = emuClick(L"카메라 벗어나기"); stPump(800);
                int m1 = ec("mouse down 300 300", r, sizeof r); for (int k = 1; k <= 6; k++) { snprintf(c, sizeof c, "mouse move %d 300", 300 + k * 30); ec(c, r, sizeof r); stPump(30); } ec("mouse up 480 300", r, sizeof r);
                ec("mouse wheel -6", r, sizeof r); stPump(1200); char st[256] = ""; ec("state", st, sizeof st);
                emuShotSave(L"camfree"); int cb = emuClick(L"카메라 맞추기"); stPump(800); char st2[256] = ""; ec("state", st2, sizeof st2);
                logLine(L"[emushot] camfree btn=%d mouse=%d fit=%d state=%hs back=%hs", cf, m1, cb, st, st2); } emuClick(L"화면 복귀"); stPump(800); } }
emuEnd:
    cmdStop(); stPump(1500);
    wchar_t p[MAX_PATH + 8]; int Lg = GetWindowTextLengthW(hLog); wchar_t *w = malloc((Lg + 1) * sizeof(wchar_t)); GetWindowTextW(hLog, w, Lg + 1);
    DWORD m; char *b = wideToUtf8(w, &m); _snwprintf(p, MAX_PATH + 8, L"%ls.log", SELFOUT); p[MAX_PATH + 7] = 0; writeFileA(p, b, m); free(w); free(b);
    for (int i = 0; i < NDOCS; i++) DOCS[i].dirty = 0;
    DestroyWindow(hMain);
}
/* --selftest: 열기 → 검사 → 실행 → HTML 만들기 → 자동완성 → 설명서 → 끝 (차례대로 · 자식이 끝날 때마다 다음) */
static int stStep;
/* --memtest <프로젝트> <로그> <횟수>: 편집 · 자동완성 · 저장 · 설명서 탭 열고 닫기
   main 다시 열기를 되풀이하며 25 번마다 메모리 (개인 · 작업 집합) · GDI · USER · 핸들 수를 로그에 — 계속 늘면 누수, 멈추면 캐시 */
static void memLog(int it) {
    typedef struct { DWORD cb, PageFaultCount; SIZE_T PeakWorkingSetSize, WorkingSetSize, a, b, c, d, PagefileUsage, PeakPagefileUsage, PrivateUsage; } PMCX;
    static BOOL (WINAPI *gpmi)(HANDLE, void *, DWORD); if (!gpmi) *(FARPROC *)&gpmi = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo");
    PMCX pm; ZeroMemory(&pm, sizeof pm); pm.cb = sizeof pm; if (gpmi) gpmi(GetCurrentProcess(), &pm, sizeof pm);
    DWORD hc = 0; GetProcessHandleCount(GetCurrentProcess(), &hc);
    logLine(L"[memtest] %d private=%lu KB ws=%lu KB gdi=%lu user=%lu handles=%lu docs=%d", it, (unsigned long)(pm.PrivateUsage / 1024), (unsigned long)(pm.WorkingSetSize / 1024),
        GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS), hc, NDOCS);
}
static void memTest(int n) {
    wchar_t mainp[MAX_PATH]; _snwprintf(mainp, MAX_PATH, L"%ls\\main.jb", PROJ); mainp[MAX_PATH - 1] = 0;
    stPump(800); memLog(0);
    for (int it = 1; it <= n; it++) {
        int k = openFile(mainp, 0); if (k < 0) break;
        SetForegroundWindow(hMain); SetFocus(hEdit);
        int L = GetWindowTextLengthW(hEdit); CHARRANGE cr = {L, L}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
        SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r"); stPump(10);
        for (const wchar_t *c = L"jaw.wa"; *c; c++) { PostMessageW(hEdit, WM_CHAR, *c, 1); stPump(8); }
        stPump(40); acClose();
        for (const wchar_t *c = L"itS(1);"; *c; c++) { PostMessageW(hEdit, WM_CHAR, *c, 1); stPump(4); }
        stPump(30);
        if (it % 3 == 0) { CURD = k; saveDoc(k); stPump(30); }
        if (it % 5 == 0 && NDOC) { int d = openFile(DOCP[it % NDOC], 1); stPump(60); if (d >= 0 && d != k) closeDoc(d); stPump(30); }
        if (it % 10 == 0) { SendMessageW(hEdit, EM_UNDO, 0, 0); stPump(20); }
        if (it % 25 == 0) memLog(it);
    }
    stPump(500); memLog(-1);
    /* 실행 출력처럼 로그를 많이 쌓음 (로그 창 상한 40 만 글자) */
    for (int r = 0; r < 6; r++) { for (int q = 0; q < 1000; q++) logLine(L"출력 %d-%d  abcdefghijklmnopqrstuvwxyz 0123456789 abcdefghijklmnopqrstuvwxyz 0123456789", r, q); stPump(50); memLog(-10 - r); }
}
static void selftestNext(void) {
    wchar_t p[MAX_PATH + 8];
    if (SHOTSONLY && stStep < 4) stStep = 4;
    switch (stStep++) {
    case 0: logLine(L"[selftest] check"); runJdhCmd(L"check", L"jdh check"); return;
    case 1: logLine(L"[selftest] run"); cmdRun(); return;
    case 2: logLine(L"[selftest] html"); cmdHtml(); return;
    case 3: logLine(L"[selftest] apk"); apkCfgLoad(); if (AC.vcode < 1) AC.vcode = 1; apkStart(); return;
    case 4: {   /* 자동완성: 끝에 "jaw." 를 치고 목록을 띄움 */
        /* 실제 입력과 같은 길: 키 메시지를 보내고 메인 루프와 같은 handleMsg 로 처리 */
        SetForegroundWindow(hMain); SetFocus(hEdit);
        int L = GetWindowTextLengthW(hEdit); CHARRANGE cr = {L, L}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
        { const wchar_t *keys = L"\rjaw.wa";
          for (const wchar_t *k = keys; *k; k++) { PostMessageW(hEdit, WM_CHAR, *k, 1); stPump(60); }
          stPump(200); }
        logLine(L"[selftest] ac items=%d first=%ls open=%d", nAcShown, nAcShown ? acAt(acShown[0])->label : L"-", acOpen());
        _snwprintf(p, MAX_PATH + 8, L"%ls-ac.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveScreenOf(hMain, p);
        { PostMessageW(hEdit, WM_KEYDOWN, VK_RETURN, 1); stPump(150);
          int ln = (int)SendMessageW(hEdit, EM_LINEFROMCHAR, (WPARAM)-1, 0); wchar_t lt[128] = L""; *(WORD *)lt = 120; int n = (int)SendMessageW(hEdit, EM_GETLINE, ln, (LPARAM)lt); if (n > 0 && n < 128) lt[n] = 0; else lt[0] = 0;
          for (wchar_t *q = lt; *q; q++) if (*q == L'\r' || *q == L'\n') *q = 0;
          logLine(L"[selftest] ac accept line=%ls open=%d", lt, acOpen()); }
        acClose();
        { int L3 = GetWindowTextLengthW(hEdit); CHARRANGE c3 = {L3, L3}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c3);   /* Use 다음: 라이브러리 목록 (GLManager 가 빠졌던 것) */
          SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r"); stPump(30);   /* 줄 바꿈은 WM_CHAR '\r' 로는 안 들어감 (RichEdit 은 WM_KEYDOWN 에서) */
          for (const wchar_t *k = L"Use "; *k; k++) { PostMessageW(hEdit, WM_CHAR, *k, 1); stPump(60); }
          stPump(150); logLine(L"[selftest] ac use space items=%d open=%d", nAcShown, acOpen());   /* 띄어 쓰자마자 목록 */
          for (const wchar_t *k = L"GL"; *k; k++) { PostMessageW(hEdit, WM_CHAR, *k, 1); stPump(60); }
          stPump(150); logLine(L"[selftest] ac use items=%d first=%ls", nAcShown, nAcShown && acOpen() ? acAt(acShown[0])->label : L"-"); acClose();
          {   /* 앞에 따라 제한: var ␣ = 형식 8 개 · 줄 가운데 = 문장 (if · var …) 없음 */
              int L4 = GetWindowTextLengthW(hEdit); CHARRANGE c4 = {L4, L4}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c4); SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r"); stPump(30);
              for (const wchar_t *k = L"var "; *k; k++) { PostMessageW(hEdit, WM_CHAR, *k, 1); stPump(60); }
              stPump(150); int nty = acOpen() ? nAcShown : 0; acClose();
              L4 = GetWindowTextLengthW(hEdit); c4.cpMin = c4.cpMax = L4; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c4); SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r"); stPump(30);
              for (const wchar_t *k = L"x = i"; *k; k++) { PostMessageW(hEdit, WM_CHAR, *k, 1); stPump(60); }
              stPump(150); int nst = 0; if (acOpen()) for (int i = 0; i < nAcShown; i++) nst += !wcscmp(acAt(acShown[i])->lib, L"@stmt"); acClose();
              logLine(L"[selftest] ac ctx var=%d exprstmt=%d", nty, nst);
              int nr[2] = {0, 0}; static const wchar_t *RT[2] = {L"run ", L"run belongObj(\"a\") "};   /* run 뒤 = 꾸밈말 8 개 · belongObj 를 쓴 뒤 = isCloned 등 5 개 */
              for (int r = 0; r < 2; r++) {
                  L4 = GetWindowTextLengthW(hEdit); c4.cpMin = c4.cpMax = L4; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c4); SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r"); SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)RT[r]); stPump(30);
                  PostMessageW(hEdit, WM_CHAR, L' ', 1); stPump(210); nr[r] = acOpen() ? nAcShown : 0; acClose(); }
              logLine(L"[selftest] ac run=%d after=%d", nr[0], nr[1]); }
          {   /* 소문자 use · 대소문자가 다른 라이브러리 (use objector) 도 별칭. 목록 · 파일 변수 (종류 var) · 블록 밖 = run */
              SetWindowTextW(hEdit, L"use objector call oje;\rvar int call myScore = 0;\rrun{\r    \r}"); stPump(30);
              int L5; wchar_t *w5 = editTextRE(&L5); wchar_t *hit = wcsstr(w5, L"run{\r    "); int p5 = hit ? (int)(hit - w5) + 9 : L5; free(w5);
              CHARRANGE c5 = {p5, p5}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c5);
              for (const wchar_t *k = L"oje.s"; *k; k++) { PostMessageW(hEdit, WM_CHAR, *k, 1); stPump(60); }
              stPump(150); int nlib = acOpen() ? nAcShown : 0;
              _snwprintf(p, MAX_PATH + 8, L"%ls-ac2.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveScreenOf(hMain, p); acClose();
              SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"etup();\r    "); stPump(30);
              for (const wchar_t *k = L"myS"; *k; k++) { PostMessageW(hEdit, WM_CHAR, *k, 1); stPump(60); }
              stPump(150); wchar_t fv[64] = L"-", fk[16] = L"-"; if (acOpen() && nAcShown) { wcsncpy(fv, acAt(acShown[0])->label, 63); fv[63] = 0; wcsncpy(fk, acAt(acShown[0])->kind, 15); fk[15] = 0; } acClose();
              L5 = GetWindowTextLengthW(hEdit); c5.cpMin = c5.cpMax = L5; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c5); SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r"); stPump(30);
              PostMessageW(hEdit, WM_CHAR, L'r', 1); stPump(150); wchar_t ft[64] = L"-"; if (acOpen() && nAcShown) { wcsncpy(ft, acAt(acShown[0])->label, 63); ft[63] = 0; } acClose();
              logLine(L"[selftest] ac file lib=%d var=%ls/%ls top=%ls", nlib, fv, fk, ft); } }
        SetWindowTextW(hEdit, L""); stPump(50);
        { const wchar_t *keys = L"run{\rif [x]{\rprint(1);\r}\r}\rloop{}";   /* 자동 들여쓰기: Enter 는 WM_KEYDOWN (VK_RETURN) 으로 */
          for (const wchar_t *k = keys; *k; k++) { if (*k == L'\r') { acClose(); PostMessageW(hEdit, WM_KEYDOWN, VK_RETURN, 1); } else PostMessageW(hEdit, WM_CHAR, *k, 1); stPump(30); }
          acClose(); PostMessageW(hEdit, WM_KEYDOWN, VK_LEFT, 1); stPump(30); PostMessageW(hEdit, WM_KEYDOWN, VK_RETURN, 1); stPump(30); PostMessageW(hEdit, WM_CHAR, L'x', 1); stPump(60); acClose();
          int L2; wchar_t *w = editTextRE(&L2); for (wchar_t *q = w; *q; q++) if (*q == L'\r') *q = L'|';
          logLine(L"[selftest] indent %ls", w); free(w); }
        {   /* 편집 메뉴: 줄 복제 → 아래로 → 주석 → 들여쓰기 → 줄 삭제 · 글자 크기 */
          SetWindowTextW(hEdit, L"a\rb\rc"); CHARRANGE z = {0, 0}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&z);
          edDup(); edMove(1); edComment(); edEachLine(1, NULL);
          int L3; wchar_t *w1 = editTextRE(&L3); for (wchar_t *q = w1; *q; q++) if (*q == L'\r') *q = L'|';
          edDelLines(); wchar_t *w2 = editTextRE(&L3); for (wchar_t *q = w2; *q; q++) if (*q == L'\r') *q = L'|';
          int z0 = ZOOM; zoomSet(150); int z1 = ZOOM, g1 = GUTW; zoomSet(z0);
          logLine(L"[selftest] edit %ls del=%ls zoom=%d gut=%d", w1, w2, z1, g1 > SC(52)); free(w1); free(w2); }
        SetWindowTextW(hEdit, DOCS[CURD].text ? DOCS[CURD].text : L""); recolor(); DOCS[CURD].dirty = 0;
        {   /* 실시간 검사: 세미콜론을 뺀 글 → 빨간 줄 · 저장 막힘 → 되돌리면 저장됨 */
            SetEnvironmentVariableW(L"JDH_LINTTEST", L"1");
            int c = CURD; wchar_t *orig = NULL;   /* 원래 글 = 디스크의 파일 (DOCS 글은 실시간 검사 타이머가 앞 시험의 글로 덮을 수 있음) */
            { DWORD fn0 = 0; char *fb0 = readFileA(DOCS[c].path, &fn0); if (fb0) { orig = utf8ToEdit(fb0, (int)fn0); free(fb0); } }
            if (!orig) orig = _wcsdup(DOCS[c].text ? DOCS[c].text : L""); size_t on = wcslen(orig);
            wchar_t *bad = malloc((on + 64) * sizeof(wchar_t)); _snwprintf(bad, on + 64, L"%ls\r\nvar int call zzLint = 1\r\n", orig); bad[on + 63] = 0;
            SetWindowTextW(hEdit, bad); recolor(); DOCS[c].dirty = 1; DOCS[c].ver++;
            int pre = lintNow(c, 120000);   /* 처음에는 실행기 (-live) 를 만드느라 오래 걸릴 수 있음 */
            int r1 = saveDoc(c);
            logLine(L"[selftest] lint pre=%d block=%d ln=%d msg=%ls", pre, !r1, DOCS[c].lintLn, DOCS[c].lintMsg);
            _snwprintf(p, MAX_PATH + 8, L"%ls-lint.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveScreenOf(hMain, p);
            SetWindowTextW(hEdit, orig); recolor(); DOCS[c].dirty = 1; DOCS[c].ver++;
            int r2 = saveDoc(c); lintMark();
            logLine(L"[selftest] lint fixed save=%d ln=%d", r2, DOCS[c].lintLn);
            SetEnvironmentVariableW(L"JDH_LINTTEST", NULL); free(orig); free(bad);
        }
        /* 설명서 */
        if (NDOC) { int k = openFile(DOCP[0], 1); logLine(L"[selftest] doc %ls lines=%d ro=%d", baseName(DOCP[0]), (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0), k >= 0 ? DOCS[k].ro : -1); }
        logLine(L"[selftest] tabs=%d", NDOCS);
        /* 그림 · 소리 보기: 프로젝트에서 처음 찾은 것 */
        for (int want = 1; want <= 2; want++) for (int i = 0; i < NTP; i++) if (mediaKind(TPATHS[i]) == want) {
            int k = openFile(TPATHS[i], 1); MSG mm; DWORD t0 = GetTickCount(); while (GetTickCount() - t0 < 400) { while (PeekMessageW(&mm, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&mm); DispatchMessageW(&mm); } Sleep(20); }
            if (want == 1) logLine(L"[selftest] img %ls ok=%d %dx%d", baseName(TPATHS[i]), MV.ok, MV.w, MV.h);
            else logLine(L"[selftest] audio %ls ok=%d len=%dms %ls", baseName(TPATHS[i]), MV.ok, MV.len, MV.err);
            _snwprintf(p, MAX_PATH + 8, L"%ls-%ls.bmp", SELFOUT, want == 1 ? L"img" : L"aud"); p[MAX_PATH + 7] = 0; saveShot(p);
            if (k >= 0) closeDoc(k);
            break;
        }
        /* 사용자 라이브러리 .jbx → 읽기 전용 설명서 탭 (선언 + lore.md + doc/) */
        for (int i = 0; i < NTP; i++) if (extIs(TPATHS[i], L".jbx")) {
            int k = openFile(TPATHS[i], 0); stPump(200);
            logLine(L"[selftest] jbx %ls tab=%d ro=%d lines=%d", baseName(TPATHS[i]), k, k >= 0 ? DOCS[k].ro : -1, (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0));
            _snwprintf(p, MAX_PATH + 8, L"%ls-jbx.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
            if (k >= 0) closeDoc(k);
            break;
        }
        /* 탐색기: 길게 눌러 끌어 옮기기 (실제 마우스 메시지) · ㄴ · 아이콘 그림 — _mv\sub\t.jb 를 _mv 로 */
        { wchar_t d1[MAX_PATH], d2[MAX_PATH], f1[MAX_PATH], f2[MAX_PATH];
          _snwprintf(d1, MAX_PATH, L"%ls\\_mv", PROJ); _snwprintf(d2, MAX_PATH, L"%ls\\sub", d1); _snwprintf(f1, MAX_PATH, L"%ls\\t.jb", d2); _snwprintf(f2, MAX_PATH, L"%ls\\t.jb", d1);
          CreateDirectoryW(d1, NULL); CreateDirectoryW(d2, NULL); writeFileA(f1, "", 0);
          treeOpenAlso(d1); treeOpenAlso(d2); treeReload(); stPump(100);
          HTREEITEM src = NULL, dst = NULL;
          for (int pass = 0; pass < 2; pass++) for (HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_ROOT, 0); it; it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXTVISIBLE, (LPARAM)it)) {
              int k = treeParam(it); if (k < 0 || k >= NTP) continue;
              if (!_wcsicmp(TPATHS[k], f1)) src = it; if (!_wcsicmp(TPATHS[k], d1)) dst = it; }
          _snwprintf(p, MAX_PATH + 8, L"%ls-tree.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
          for (int mi = 0; mi < 3; mi++) { MBSHOT = mi + 1; SetTimer(NULL, 0, 500, mbarShotT); mbarOpen(mi); stPump(50); }   /* 메뉴 막대: 파일 · 편집 · 보기 를 연 그림 (-mfile · -medit · -mview) */
          int okm = 0;
          if (src && dst) {
              RECT rs, rd; *(HTREEITEM *)&rs = src; SendMessageW(hTree, TVM_GETITEMRECT, FALSE, (LPARAM)&rs); *(HTREEITEM *)&rd = dst; SendMessageW(hTree, TVM_GETITEMRECT, FALSE, (LPARAM)&rd);
              LPARAM ps = MAKELPARAM(SC(60), (rs.top + rs.bottom) / 2), pd = MAKELPARAM(SC(60), (rd.top + rd.bottom) / 2);
              PostMessageW(hTree, WM_LBUTTONDOWN, MK_LBUTTON, ps); stPump(650);
              int dragging = TD.drag;
              PostMessageW(hTree, WM_MOUSEMOVE, MK_LBUTTON, pd); stPump(60); PostMessageW(hTree, WM_LBUTTONUP, 0, pd); stPump(150);
              okm = dragging && fileExists(f2) && !fileExists(f1);
          }
          logLine(L"[selftest] tree move ok=%d (src=%d dst=%d)", okm, src != NULL, dst != NULL);
          {   /* 실행이 끝날 때처럼 목록을 다시 만들어도 옆 파일이 열리지 않음 · 누르면 열림 (이미 골라진 줄도) */
              int n0 = NDOCS, c0 = CURD, okq, okk = 0; HTREEITEM hit = NULL; wchar_t fp[MAX_PATH]; _snwprintf(fp, MAX_PATH, L"%ls\\st_side.log2", PROJ); fp[MAX_PATH - 1] = 0; writeFileA(fp, "x", 1); treeReload(); stPump(60);
              for (int q = 0; q < 2; q++) { hit = NULL; for (HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_ROOT, 0); it; it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)it)) { int k = treeParam(it); if (k >= 0 && k < NTP && !_wcsicmp(TPATHS[k], fp)) hit = it; }
                  SendMessageW(hTree, TVM_SELECTITEM, TVGN_CARET, (LPARAM)hit); if (!q) { SetFocus(hTree); treeReload(); stPump(120); SetFocus(hEdit); SetFocus(hTree); stPump(60); } }
              okq = hit && NDOCS == n0 && CURD == c0;
              if (hit) { RECT rs; SendMessageW(hTree, TVM_ENSUREVISIBLE, 0, (LPARAM)hit); *(HTREEITEM *)&rs = hit; SendMessageW(hTree, TVM_GETITEMRECT, FALSE, (LPARAM)&rs); LPARAM ps = MAKELPARAM(SC(60), (rs.top + rs.bottom) / 2); PostMessageW(hTree, WM_LBUTTONDOWN, MK_LBUTTON, ps); PostMessageW(hTree, WM_LBUTTONUP, 0, ps); stPump(150);
                  okk = CURD >= 0 && !_wcsicmp(DOCS[CURD].path, fp); if (okk) closeDoc(CURD); }
              int okt = 0, oke = 0; hit = NULL; for (HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_ROOT, 0); it; it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)it)) { int k = treeParam(it); if (k >= 0 && k < NTP && !_wcsicmp(TPATHS[k], fp)) hit = it; }
              if (hit) {   /* 글자로 이름 찾기 = 고르기만 · Enter = 열기 */
                  SendMessageW(hTree, TVM_SELECTITEM, TVGN_CARET, 0); SetFocus(hTree); n0 = NDOCS; c0 = CURD;
                  for (const wchar_t *q = L"st_side"; *q; q++) SendMessageW(hTree, WM_CHAR, *q, 1);
                  stPump(80); okt = NDOCS == n0 && CURD == c0 && (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_CARET, 0) == hit;
                  SendMessageW(hTree, TVM_SELECTITEM, TVGN_CARET, (LPARAM)hit); SendMessageW(hTree, WM_KEYDOWN, VK_RETURN, 1); stPump(80);
                  oke = CURD >= 0 && !_wcsicmp(DOCS[CURD].path, fp); if (oke) closeDoc(CURD);
              }
              DeleteFileW(fp); treeReload(); logLine(L"[selftest] tree quiet ok=%d click=%d type=%d enter=%d", okq, okk, okt, oke);
          }
          {   /* 이름이 낯선 글자 파일: 열림 · 저장해도 글자 방식 · 줄 끝 그대로 · 글자가 아닌 것은 열지 않음 */
              const struct { const wchar_t *nm; const char *b; int n, open; } F[] = {
                  {L"st_note.log2", "a\r\nb\r\n", 6, 1}, {L"st_noext", "k = \xEA\xB0\x80\n", 8, 1}, {L"st_bom.conf", "\xEF\xBB\xBFx\ny", 6, 1},
                  {L"st_16.reg", "\xFF\xFE" "a\0\r\0\n\0", 8, 1}, {L"st_old.nfo", "\xE9 old\r\n", 7, 1}, {L"st_949.ini", "k=\xC7\xD1\xB1\xDB\r\n", 8, 1}, {L"st_bad.cfg", "\xFF\x81\n\xE9", 4, 1}, {L"st_bin.dat", "\x01\0\x02\0", 4, 0} };
              int oke = 1; wchar_t why[80] = L"";
              for (int q = 0; q < 8; q++) {
                  wchar_t fp[MAX_PATH]; _snwprintf(fp, MAX_PATH, L"%ls\\%ls", PROJ, F[q].nm); fp[MAX_PATH - 1] = 0; writeFileA(fp, F[q].b, (DWORD)F[q].n);
                  int k = openFile(fp, 0); if ((k >= 0) != F[q].open) { oke = 0; _snwprintf(why, 80, L"%ls open=%d", F[q].nm, k); }
                  if (k >= 0) {
                      DOCS[k].dirty = 1; saveDoc(k); DWORD m = 0; char *r = readFileA(fp, &m);
                      if (!r || m != (DWORD)F[q].n || memcmp(r, F[q].b, m)) { oke = 0; _snwprintf(why, 80, L"%ls save n=%lu enc=%d acp=%u b0=%02x", F[q].nm, (unsigned long)m, DOCS[k].enc, sysCp(), r && m ? (unsigned char)r[0] : 0); }
                      free(r); closeDoc(k);
                  }
                  DeleteFileW(fp);
              }
              logLine(L"[selftest] anytext ok=%d %ls", oke, why);
          }
          {   /* 다른 언어 파일: 열림 · 그 언어로 칠함 (js 키워드 · 문자열 · 주석 · C 의 여러 줄 주석 · #include) */
              const char *srcs[3] = {"const x = 'a'; // c\nfunction f() {}\n", "#include <stdio.h>\n/* a\nb */ int y;\n", "{\"a\": [1, true]}\n"};
              const wchar_t *nm[3] = {L"st_lang.js", L"st_lang.c", L"st_lang.json"}; int okc = 1; wchar_t why[160] = L"";
              for (int q = 0; q < 3; q++) {
                  wchar_t fp[MAX_PATH]; _snwprintf(fp, MAX_PATH, L"%ls\\%ls", PROJ, nm[q]); fp[MAX_PATH - 1] = 0;
                  writeFileA(fp, srcs[q], (DWORD)strlen(srcs[q]));
                  if (openFile(fp, 0) < 0) { okc = 0; wcscpy(why, L"open"); DeleteFileW(fp); continue; }
                  /* 글자 위치 → 색 (RichEdit 은 줄 끝이 한 칸): js = const (0 · 키워드) · 'a' (10 · 문자열) · // c (15 · 주석) · function (20)
                   *   c = 셋째 줄만 칠해 봄 (앞 줄의 여는 표시를 훑어 앎 · blockBefore): b (24 · 여러 줄 주석) · int (29 · 형식) → 모두 칠한 뒤 #include (0) · <stdio.h> (9 · 문자열) */
                  int at[3][4] = {{0, 10, 15, 20}, {24, 29, 0, 9}, {1, 6, 7, 10}}, want[3][4] = {{C_KW, C_STR, C_COM, C_KW}, {C_COM, C_TYPE, C_KW, C_STR}, {C_JKEY, C_BR2, C_JNUM, C_JLIT}};   /* json: "a" 키 · [ 둘째 깊이 · 1 · true */
                  if (q == 1) { paintRange(0, -1, C_TEXT); lkReset(); colorLines(2, 2); } else colorLines(0, 10);
                  for (int k = 0; k < 4; k++) {
                      if (q == 1 && k == 2) colorLines(0, 10);
                      CHARRANGE cr = {at[q][k], at[q][k] + 1}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
                      CHARFORMAT2W cf; ZeroMemory(&cf, sizeof cf); cf.cbSize = sizeof cf; cf.dwMask = CFM_COLOR; SendMessageW(hEdit, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
                      if (cf.crTextColor != colOf(want[q][k])) { okc = 0; _snwprintf(why, 160, L"%ls@%d=%06lx", nm[q], at[q][k], (unsigned long)cf.crTextColor); }
                  }
                  closeDoc(CURD); DeleteFileW(fp);
              }
              logLine(L"[selftest] lang ok=%d %ls", okc, why);
          }
          {   /* 로그 칸의 링크 [[…]]: 실행기가 찍는 꼴을 둘로 나눠 넣어도 (ESC 가 중간에서 끊김) 링크 하나 · 그 색 */
              int n0 = NLK;
              logAppend(L"[selftest] link \x1b]8;;https://www.yaju.com\x1b\\\x1b[38;2;255;0;0m\x1b[4mwww.ya");
              logAppend(L"ju.com\x1b[24m\x1b[39m\x1b]8;;\x1b\\ end\r\n");
              int okl = NLK == n0 + 1 && !wcscmp(LKS[NLK - 1].url, L"https://www.yaju.com") && LKS[NLK - 1].b - LKS[NLK - 1].a == 12;
              wchar_t tx[64] = L""; if (NLK > n0 && LKS[NLK - 1].b - LKS[NLK - 1].a < 60) { TEXTRANGEW tr; tr.chrg.cpMin = LKS[NLK - 1].a; tr.chrg.cpMax = LKS[NLK - 1].b; tr.lpstrText = tx; SendMessageW(hLog, EM_GETTEXTRANGE, 0, (LPARAM)&tr); okl = okl && !wcscmp(tx, L"www.yaju.com"); }
              logLine(L"[selftest] link ok=%d (n=%d len=%d text=%ls)", okl, NLK - n0, NLK > n0 ? (int)(LKS[NLK - 1].b - LKS[NLK - 1].a) : -1, tx);
          }
          wchar_t from[MAX_PATH + 2]; ZeroMemory(from, sizeof from); wcscpy(from, d1);
          SHFILEOPSTRUCTW op; ZeroMemory(&op, sizeof op); op.wFunc = FO_DELETE; op.pFrom = from; op.fFlags = FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI; SHFileOperationW(&op);
          treeReload(); }
        { DlgCtx c1 = {0, 0, setCmd}; sTab = 0; shotDialog(buildSettings(&c1), L"set"); sTab = 1; shotDialog(buildSettings(&c1), L"set-func"); sTab = 2; shotDialog(buildSettings(&c1), L"set-patch"); sTab = 3; shotDialog(buildSettings(&c1), L"set-bug"); sTab = 4; shotDialog(buildSettings(&c1), L"set-sound"); sTab = 0; { DlgCtx ci = {0, 0, impCmd}; shotDialog(buildImportant(&ci), L"imp"); } { JbpInfo ji; char je[100]; jbpInfoParse("{\"id\":\"blocks\",\"name\":\"블록 편집기\",\"version\":\"1.0\",\"author\":\"JawBreaker\",\"description\":\"코드 칸을 스크래치처럼 블록으로 바꿉니다 (예시)\",\"dll\":\"blocks.dll\"}", &ji, je, sizeof je); DlgCtx cj = {0, 0, jbpDlgCmd}; shotDialog(buildJbpInstall(&cj, &ji), L"jbp"); } SAFE = 1; { DlgCtx ci = {0, 0, impCmd}; shotDialog(buildImportant(&ci), L"imp-safe"); } setTitle(); InvalidateRect(hMain, NULL, FALSE); stPump(300); { wchar_t sp[MAX_PATH + 16]; _snwprintf(sp, MAX_PATH + 16, L"%ls-safe.bmp", SELFOUT); sp[MAX_PATH + 15] = 0; saveShot(sp); } SAFE = 0; sTab = 0; setTitle(); InvalidateRect(hMain, NULL, FALSE); DlgCtx c2 = {0, 0, apkCmd}; shotDialog(buildApk(&c2), L"apk"); DlgCtx c3 = {0, 0, nfCmd}; shotDialog(buildNewFile(&c3, 0, NULL), L"newfile"); DlgCtx c4 = {0, 0, pbDlgCmd}; shotDialog(buildPort(&c4), L"port"); pbDlg = NULL; DlgCtx c5 = {0, 0, paCmd}; shotDialog(buildPlApply(&c5), L"plapply"); }
        if (SHOTSONLY) shotPickFolder();
        { HMENU m = menuNew(); menuAdd(m, 1, L"x", L"x", NULL, 0); DestroyMenu(m); }
        logLine(L"[selftest] theme=%d ram=%d lang=%ls", CFG.mono, CFG.ram, LANGCODE[LANG]);
        _snwprintf(p, MAX_PATH + 8, L"%ls.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
        for (int i = 0; i < NDOCS; i++) if (DOCS[i].kind == 3) {   /* 플러그인 탭 (API II tabView · shots.yml 이 Emulator 를 켬) */
            int keep = CURD; docStash(); docShow(i); stPump(1500);
            _snwprintf(p, MAX_PATH + 8, L"%ls-emu.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
            logLine(L"[selftest] plugin tab %ls", DOCS[i].path);
            if (keep >= 0 && keep < NDOCS) { docStash(); docShow(keep); } break; }
        for (int i = 0; i < NPLB; i++) if (!wcscmp(PLB[i].tip, L"Recorder") && PLB[i].fn && PLB[i].h) {   /* Recorder 단추 → 녹화 메뉴 (팝업) 를 띄운 채 그림 */
            RECT br; GetWindowRect(PLB[i].h, &br); SetCursorPos((br.left + br.right) / 2, br.bottom - 4); SetForegroundWindow(hMain); stPump(300);
            _snwprintf(MENUSHOT, MAX_PATH + 16, L"%ls-recmenu.bmp", SELFOUT); MENUSHOT[MAX_PATH + 15] = 0;
            MSNEXT = 5;   /* 녹화 · 매크로 · 해상도 · 화질 · fps → fps 하위 메뉴 (지금 값 ✓ 줄이 선택된 채 열려야 함) */
            SetTimer(NULL, 0, 900, menuShotTimer); PLB[i].fn(PLB[i].ud);
            { DWORD t0 = GetTickCount(); while (GetTickCount() - t0 < 2500 && GetFileAttributesW(MENUSHOT) == INVALID_FILE_ATTRIBUTES) stPump(100); }
            logLine(L"[selftest] recorder menu shot=%d sub=%d", 1, GetFileAttributesW(MENUSHOT) != INVALID_FILE_ATTRIBUTES); break; }
        if (NPLS) {   /* 오른쪽 사이드바 (shots.yml 이 Styler 를 켬) — 펼친 그림 · 「프로젝트」 로 바꾼 그림 */
            int keepS = SIDEON, sk = 0; for (int k = 0; k < NPLS; k++) if (!wcscmp(PLS[k].title, L"Styler")) sk = k;   /* 패널 차례는 폴더 순서 (LayerCake 가 앞에 올 수 있음) — 이름으로 찾음 */
            { wchar_t mp[MAX_PATH]; _snwprintf(mp, MAX_PATH, L"%ls\\main.jb", PROJ); mp[MAX_PATH - 1] = 0; phOpen(mp); }   /* 코드 도식은 JB 파일로 */
            SIDEON = sk; layout(); stPump(800);
            _snwprintf(p, MAX_PATH + 8, L"%ls-styler.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
            HWND kid = GetWindow(PLS[sk].h, GW_CHILD); if (!kid) kid = PLS[sk].h;   /* OS 공통 Styler = 사이드바 창 자체에 그림 */
            if (kid) { LPARAM at = MAKELPARAM(SC(10) + SC(76) + SC(30), SC(20)); SendMessageW(kid, WM_LBUTTONDOWN, MK_LBUTTON, at); SendMessageW(kid, WM_LBUTTONUP, 0, at); stPump(800);
                       _snwprintf(p, MAX_PATH + 8, L"%ls-styler-proj.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p); }
            SIDEMAX = 1; layout(); viewSync(); stPump(600);   /* 사이드바 전체화면 (편집기 · 탭 자리 · 로그는 그대로) */
            _snwprintf(p, MAX_PATH + 8, L"%ls-styler-max.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
            SIDEMAX = 0; layout(); viewSync();
            logLine(L"[selftest] side panels=%d", NPLS);
            { int mk = -1; for (int k = 0; k < NPLS; k++) if (!wcscmp(PLS[k].title, L"ModelList")) mk = k;   /* ModelList (shots.yml 이 켬) — 코드를 넣어 트리 · 칸 · 미리보기 · 전체화면 (로그까지 덮음) */
              typedef int (*MlIn)(const char *); HMODULE mm = phPlugin(L"modellist"); MlIn in = mm ? (MlIn)(void *)GetProcAddress(mm, "modellist_code_in") : NULL;
              if (mk >= 0 && in) {
                  int n = in("Use obJector call oje;\nUse jook call jook;\nrun{\n    oje.setCube([0, 1, 0], [2, 1, 2], \"base\", \"#e08040\");\n    oje.setRotation(\"base\", [0, 30, 0]);\n    oje.setObjColor(\"base_1\", \"#4080e0\");\n"
                             "    oje.setSphere([0, 2.5, 0], [1, 1, 1], \"head\", \"#b69cff\");\n    jook.setBox([0, 1, 0], [2, 1, 2], \"base\", 0.5, true);\n    jook.setBall([0, 2.5, 0], 0.5, \"head\", 0.5, true);\n"
                             "    oje.setMesh([2.2, 0.5, 0], [1, 1, 1], \"tri\", [[0, 0, 0], [1, 0, 0], [0, 1, 0]], [[1, 2, 3]], \"#ffd166\");\n    jook.groupizeObj(\"base\", \"head\") as (\"bot\");\n}\n");
                  SIDEON = mk; SIDEMAX = 0; layout(); viewSync(); stPump(800);
                  _snwprintf(p, MAX_PATH + 8, L"%ls-modellist.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                  typedef int (*MlTool)(int, const char *); MlTool tl = (MlTool)(void *)GetProcAddress(mm, "modellist_tool");
                  if (HOST.sideMax) HOST.sideMax(PLS[mk].h, 2); if (tl) tl(2, "bot"); stPump(800);
                  _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-full.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                  if (tl) { tl(3, "base"); stPump(500); _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-pivot.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p); tl(0, "bot"); }
                  {   /* 사람 모양 — 부분마다 피벗 (jook.setCenter) 을 관절 (어깨 · 팔꿈치 · 엉덩이 · 무릎 · 목 · 허리) 에 맞춤 · 피벗 도구로 묶음을 고르면 모든 관절 점이 보임 */
                      int nh = in("Use obJector call oje;\nUse jook call jook;\nrun{\n    oje.setCube([0, 2.9, 0], [1.2, 1.6, 0.6], \"torso\", \"#4080e0\");\n    jook.setBox([0, 2.9, 0], [1.2, 1.6, 0.6], \"torso\", 0.5, true);\n    jook.setCenter(\"torso\", [0, -0.8, 0]);\n    oje.setSphere([0, 4.15, 0], [0.8, 0.8, 0.8], \"head\", \"#ffd1a6\");\n    jook.setBall([0, 4.15, 0], 0.4, \"head\", 0.5, true);\n    jook.setCenter(\"head\", [0, -0.4, 0]);\n    oje.setCube([0.904, 3.127, 0], [0.3, 0.9, 0.3], \"arm_r\", \"#e08040\");\n    oje.setRotation(\"arm_r\", [0, 0, 20]);\n    jook.setBox([0.904, 3.127, 0], [0.3, 0.9, 0.3], \"arm_r\", 0.5, true);\n    jook.setCenter(\"arm_r\", [0, 0.45, 0]);\n    oje.setCube([1.444, 2.601, 0], [0.26, 0.8, 0.26], \"hand_r\", \"#ffd1a6\");\n    oje.setRotation(\"hand_r\", [0, 0, 75]);\n    jook.setBox([1.444, 2.601, 0], [0.26, 0.8, 0.26], \"hand_r\", 0.5, true);\n    jook.setCenter(\"hand_r\", [0, 0.4, 0]);\n    oje.setCube([-0.866, 3.115, 0], [0.3, 0.9, 0.3], \"arm_l\", \"#e08040\");\n    oje.setRotation(\"arm_l\", [0, 0, -15]);\n    jook.setBox([-0.866, 3.115, 0], [0.3, 0.9, 0.3], \"arm_l\", 0.5, true);\n    jook.setCenter(\"arm_l\", [0, 0.45, 0]);\n    oje.setCube([-1.052, 2.287, 0], [0.26, 0.8, 0.26], \"hand_l\", \"#ffd1a6\");\n    oje.setRotation(\"hand_l\", [0, 0, -10]);\n    jook.setBox([-1.052, 2.287, 0], [0.26, 0.8, 0.26], \"hand_l\", 0.5, true);\n    jook.setCenter(\"hand_l\", [0, 0.4, 0]);\n    oje.setCube([0.4, 1.605, 0], [0.38, 1, 0.38], \"leg_r\", \"#3a4152\");\n    oje.setRotation(\"leg_r\", [0, 0, 8]);\n    jook.setBox([0.4, 1.605, 0], [0.38, 1, 0.38], \"leg_r\", 0.5, true);\n    jook.setCenter(\"leg_r\", [0, 0.5, 0]);\n    oje.setCube([0.434, 0.611, 0], [0.34, 1, 0.34], \"shin_r\", \"#3a4152\");\n    oje.setRotation(\"shin_r\", [0, 0, -4]);\n    jook.setBox([0.434, 0.611, 0], [0.34, 1, 0.34], \"shin_r\", 0.5, true);\n    jook.setCenter(\"shin_r\", [0, 0.5, 0]);\n    oje.setCube([-0.4, 1.605, 0], [0.38, 1, 0.38], \"leg_l\", \"#3a4152\");\n    oje.setRotation(\"leg_l\", [0, 0, -8]);\n    jook.setBox([-0.4, 1.605, 0], [0.38, 1, 0.38], \"leg_l\", 0.5, true);\n    jook.setCenter(\"leg_l\", [0, 0.5, 0]);\n    oje.setCube([-0.434, 0.611, 0], [0.34, 1, 0.34], \"shin_l\", \"#3a4152\");\n    oje.setRotation(\"shin_l\", [0, 0, 4]);\n    jook.setBox([-0.434, 0.611, 0], [0.34, 1, 0.34], \"shin_l\", 0.5, true);\n    jook.setCenter(\"shin_l\", [0, 0.5, 0]);\n    jook.groupizeObj(\"torso\", \"head\", \"arm_r\", \"hand_r\", \"arm_l\", \"hand_l\", \"leg_r\", \"shin_r\", \"leg_l\", \"shin_l\") as (\"human\");\n}\n");
                      if (tl) tl(3, "human"); stPump(800);
                      _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-rig.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                      logLine(L"[selftest] modellist rig nodes=%d full=%d", nh, SIDEMAX); if (tl) tl(0, NULL); }
                  {   /* (0.9.8 KefRame) 키프레임 · 초록 경로 (곡선 · 가운데 점) · 오른쪽 「키프레임」 칸 → 아래 애니메이팅 칸 (박학동 wave · 400 ms 자세) */
                      typedef int (*MlKef)(int, int, const char *, int); MlKef kf = (MlKef)(void *)GetProcAddress(mm, "modellist_kef");
                      int nk = in("Use jawbreaker call jaw;\n"
                                 "Use obJector call oje;\n"
                                 "Use jook call jook;\n"
                                 "Use wakppuBall call wak;\n"
                                 "Use KefRame call kef;\n"
                                 "run{\n"
                                 "    oje.setDisplay();\n"
                                 "    oje.setupObject();\n"
                                 "    oje.setDisplayColor(\"#1b2230\");\n"
                                 "    oje.setLight([-0.5, 1, 0.4], 0.9);\n"
                                 "    oje.setCamera([3.5, 3.4, 9], [0, 2.4, 0]);\n"
                                 "    oje.setPlane([0, 0, 0], [16, 0, 12], \"ground\", \"#3b4250\");\n"
                                 "    jook.setMaterial(\"살\", 0.6, 1, 0.1, [3, 0.6, 0.5, 0.6]);\n"
                                 "\n"
                                 "    oje.setCube([0, 2.9, 0], [1.2, 1.6, 0.6], \"Torso\", \"#4080e0\");\n"
                                 "    jook.setBox([0, 2.9, 0], [1.2, 1.6, 0.6], \"Torso\", 1, false);\n"
                                 "    oje.setSphere([0, 4.15, 0], [0.8, 0.8, 0.8], \"Head\", \"#ffd1a6\");\n"
                                 "    jook.setBall([0, 4.15, 0], 0.4, \"Head\", 0.5, false);\n"
                                 "    oje.setCube([0.75, 3.2, 0], [0.3, 0.9, 0.3], \"Arm_R\", \"#e08040\");\n"
                                 "    jook.setBox([0.75, 3.2, 0], [0.3, 0.9, 0.3], \"Arm_R\", 0.3, false);\n"
                                 "    jook.setCenter(\"Arm_R\", [0, 0.45, 0]);\n"
                                 "    oje.setCube([0.75, 2.35, 0], [0.28, 0.8, 0.28], \"Fore_R\", \"#e08040\");\n"
                                 "    jook.setBox([0.75, 2.35, 0], [0.28, 0.8, 0.28], \"Fore_R\", 0.3, false);\n"
                                 "    jook.setCenter(\"Fore_R\", [0, 0.4, 0]);\n"
                                 "    oje.setCube([0.75, 1.75, 0], [0.26, 0.4, 0.26], \"Palm_R\", \"#ffd1a6\");\n"
                                 "    jook.setBox([0.75, 1.75, 0], [0.26, 0.4, 0.26], \"Palm_R\", 0.1, false);\n"
                                 "    oje.setCube([0.75, 1.48, 0.06], [0.22, 0.14, 0.1], \"Fingers_R\", \"#ffd1a6\");\n"
                                 "    jook.setBox([0.75, 1.48, 0.06], [0.22, 0.14, 0.1], \"Fingers_R\", 0.05, false);\n"
                                 "    jook.groupizeObj(\"Palm_R\", \"Fingers_R\") as (\"Hand_R\");\n"
                                 "    oje.setCube([-0.3, 1.05, 0], [0.38, 1.3, 0.38], \"Leg_L\", \"#3a4152\");\n"
                                 "    jook.setBox([-0.3, 1.05, 0], [0.38, 1.3, 0.38], \"Leg_L\", 0.5, false);\n"
                                 "    jook.setCenter(\"Leg_L\", [0, 0.65, 0]);\n"
                                 "    oje.setCube([0.3, 1.05, 0], [0.38, 1.3, 0.38], \"Leg_R\", \"#3a4152\");\n"
                                 "    jook.setBox([0.3, 1.05, 0], [0.38, 1.3, 0.38], \"Leg_R\", 0.5, false);\n"
                                 "    jook.setCenter(\"Leg_R\", [0, 0.65, 0]);\n"
                                 "    jook.groupizeObj(\"Torso\", \"Head\", \"Arm_R\", \"Fore_R\", \"Hand_R\", \"Leg_L\", \"Leg_R\") as (\"ParkHakDong\");\n"
                                 "    kef.setObjAnchored(\"ParkHakDong\");\n"
                                 "\n"
                                 "    kef.setBone(\"ParkHakDong.Arm_R\", \"ParkHakDong.Fore_R\", 1);\n"
                                 "    kef.setBone(\"ParkHakDong.Fore_R\", \"ParkHakDong.Hand_R\");\n"
                                 "    kef.setVector([0, 0, 1], \"front\");\n"
                                 "    kef.setVectorOf(\"ParkHakDong.Torso\", \"up\", \"bodyUp\");\n"
                                 "\n"
                                 "    kef.setAnim(\"ParkHakDong\", \"wave\");\n"
                                 "    kef.setPoint(\"w0\", \"wave\", 0);\n"
                                 "    kef.setPoint(\"w1\", \"wave\", 400);\n"
                                 "    kef.setPoint(\"w2\", \"wave\", 700);\n"
                                 "    kef.setPoint(\"w3\", \"wave\", 1000);\n"
                                 "    kef.setPointMovement(\"ParkHakDong.Arm_R\", [\"w0\", \"w1\"], 2, \"front\", 150, false, 1);\n"
                                 "    kef.setPointMovement(\"ParkHakDong.Hand_R\", [\"w1\", \"w2\"], 2, \"bodyUp\", 30, false, 2);\n"
                                 "    kef.setPointMovement(\"ParkHakDong.Hand_R\", [\"w2\", \"w3\"], 2, \"bodyUp\", -30, false, 2);\n"
                                 "    kef.setPointMovement(\"ParkHakDong.Head\", [\"w0\", \"w1\"], 1, [0, 4.15, 0], [0.1, 4.25, 0], 1);\n"
                                 "    kef.setAnimAnchor(\"ParkHakDong\", \"wave\", \"ParkHakDong.Fore_R\");\n"
                                 "\n"
                                 "    kef.setAnim(\"ParkHakDong\", \"step\");\n"
                                 "    kef.setPoint(\"s0\", \"step\", 0);\n"
                                 "    kef.setPoint(\"s1\", \"step\", 500);\n"
                                 "    kef.setPointMovement(\"ParkHakDong.Leg_L\", [\"s0\", \"s1\"], 2, \"X\", 25, false, 3);\n"
                                 "    kef.setPointMovement(\"ParkHakDong.Leg_R\", [\"s0\", \"s1\"], 2, \"X\", -25, false, 3);\n"
                                 "    kef.setPose(\"ParkHakDong\", \"wave\", 400) as (\"handUp\");\n"
                                 "\n"
                                 "    oje.setPoint([-5, 0.6, 2], \"k1\");\n"
                                 "    oje.setPoint([-3, 2.2, 2], \"k2\");\n"
                                 "    oje.setPoint([-2, 3.4, 1], \"k3\");\n"
                                 "    oje.setPoint([-1, 2.2, 0], \"k4\");\n"
                                 "    oje.setPoint([-4, 0.6, -2], \"k5\");\n"
                                 "    kef.setKeyFrame(\"k1\");\n"
                                 "    kef.setKeyFrame(\"k2\");\n"
                                 "    kef.setKeyFrame(\"k3\");\n"
                                 "    kef.setKeyFrame(\"k4\");\n"
                                 "    kef.setKeyFrame(\"k5\");\n"
                                 "    kef.setCurve([\"k2\", \"k3\", \"k4\"], 1);\n"
                                 "    kef.setMiddlePoint([\"k4\", \"k5\"], [-1.5, 0.6, -2], \"m\");\n"
                                 "    oje.setSphere([-5, 0.6, 2], [0.5, 0.5, 0.5], \"drone\", \"#e05050\");\n"
                                 "    kef.setObjKef([\"k1\", \"k2\", \"k3\", \"k4\", \"k5\"], \"drone\", \"air\");\n"
                                 "    kef.moveasKef(\"drone\", \"air\", 4, 0);\n"
                                 "\n"
                                 "}\n"
                                 "\n");
                      if (kf) kf(1, 0, NULL, -1); if (tl) tl(0, NULL); stPump(800);
                      _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-kef.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                      if (kf) kf(0, 1, "wave", 400); stPump(800);
                      _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-kef-anim.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                      logLine(L"[selftest] modellist kef nodes=%d keyframes=%d", nk, kf ? kf(0, 0, NULL, -1) : -1);
                      {   /* 손가락 시뮬레이터 리깅 (shots.yml 이 examples/fingers/main.jb 를 fingers-rig.jb 로 둠 · 함수 펼치기) — 뼈 · 피벗 (관절) · 검지 접기 · 엄지 감싸기 */
                          wchar_t fp[MAX_PATH + 32]; _snwprintf(fp, MAX_PATH + 32, L"%ls\\fingers-rig.jb", PROJ); fp[MAX_PATH + 31] = 0;
                          DWORD fl; char *fs = readFileA(fp, &fl);
                          if (fs) { int nf = in(fs); free(fs);
                              if (kf) kf(1, 0, NULL, -1); if (tl) tl(3, "Hand"); stPump(800);
                              _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-fingers.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                              if (tl) tl(0, NULL); if (kf) kf(1, 1, "foldI", 200); stPump(800);
                              _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-fingers-anim.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                              if (kf) kf(0, 1, "thumbWrap", 300); stPump(800);
                              _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-fingers-thumb.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                              {   /* 뼈 ↔ 노드 트리: 검지 첫마디 (I1) 를 X 60° 돌리면 뼈 자식 I2 · I3 가 관절 둘레로 따라옴 · 트리에 뼈 들여쓰기 · 복사 코드에 setBone */
                                  typedef int (*MlSet)(const char *, int, double); MlSet st = (MlSet)(void *)GetProcAddress(mm, "modellist_set");
                                  typedef char *(*MlOut)(int); typedef void (*MlFree)(void *); MlOut co = (MlOut)(void *)GetProcAddress(mm, "modellist_code_out"); MlFree cf = (MlFree)(void *)GetProcAddress(mm, "modellist_free");
                                  if (kf) kf(1, 0, NULL, -1); int si = st ? st("I1", 3, 60) : -2; stPump(800);
                                  _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-fingers-tree.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                                  int nbone = 0; char *cs = co ? co(1) : NULL; if (cs) { for (const char *q = cs; (q = strstr(q, ".setBone(")); q++) nbone++; if (cf) cf(cs); }
                                  logLine(L"[selftest] modellist fingers set=%d setBone=%d", si, nbone); }
                              {   /* 아래 칸 키프레임 편집: 새 애니메이션 → 키프레임 0 · 500 ms → 두 개 고른 채 I1 회전 무브먼트 → 끝 70° → 250 ms 자세 · 내보낸 코드에 setPointMovement */
                                  typedef int (*MlAn)(int, const char *, double); MlAn an = (MlAn)(void *)GetProcAddress(mm, "modellist_anim");
                                  typedef char *(*MlOut)(int); typedef void (*MlFree)(void *); MlOut co = (MlOut)(void *)GetProcAddress(mm, "modellist_code_out"); MlFree cf = (MlFree)(void *)GetProcAddress(mm, "modellist_free");
                                  int na = -9, nk = -9, nm = -9, nmv = 0;
                                  if (an) { na = an(0, "I1", 0); an(1, NULL, 0); nk = an(1, NULL, 500); nm = an(3, "I1", 2); an(12, NULL, 70); an(5, NULL, 250); }
                                  stPump(800); _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-anim-edit.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                                  char *cs = co ? co(1) : NULL; if (cs) { for (const char *q = cs; (q = strstr(q, ".setPointMovement(")); q++) nmv++; if (cf) cf(cs); }
                                  logLine(L"[selftest] modellist anim edit anims=%d keys=%d moves=%d code=%d", na, nk, nm, nmv); }
                              logLine(L"[selftest] modellist fingers nodes=%d keyframes=%d", nf, kf ? kf(0, 0, NULL, -1) : -1); if (kf) kf(0, 0, NULL, -1); } } }
                  {   /* 부드러운 모델링: 도형 · 회전체 · 메타볼 · 직접 만든 면 · 면 곡선 · 다듬기 → 미리보기 · 만들기 목록 (네 칸) · 내보낸 코드 */
                      int ns = in("Use obJector call oje;\nrun{\n    oje.setupObject();\n"
                                  "    oje.setShape([-2.4, 0, 0], [1, 1, 1], \"cyl\", \"cylinder\", 24, \"#7fb3ff\");\n    oje.setShape([-1.2, 0, 0], [1, 1, 1], \"tor\", \"torus\", [24, 12, 0.35], \"#ff9f6e\");\n"
                                  "    oje.setShape([0, 0, 0], [1, 1, 1], \"arc\", \"arch\", 16, \"#c8a07a\");\n    oje.setShape([1.2, 0, 0], [1, 1, 1], \"stp\", \"stairs\", 5, \"#9ab0c8\");\n"
                                  "    oje.setLathe([2.4, 0, 0], [1, 1, 1], \"vase\", [[0, -0.5], [0.3, -0.5], [0.45, -0.15], [0.2, 0.3], [0.28, 0.5], [0, 0.5]], 24, \"#6fb7c9\");\n"
                                  "    oje.setBlob([-1.8, 0, 1.4], [1, 1, 1], \"blob\", [[-0.28, 0, 0, 0.35], [0.28, 0, 0, 0.35], [0, 0.3, 0, 0.25]], 32, \"#7fe0c0\");\n"
                                  "    oje.setCube([0, 0, 1.4], [1, 1, 1], \"pillow\", \"#e07050\");\n    oje.setFaceCurve(\"pillow\", 1, 0.35, 6);\n    oje.setSmooth(\"pillow\", 0);\n"
                                  "    oje.setSurface([1.8, 0, 1.4], [1, 1, 1], \"hex\", [[0.5, 0.5, 0], [0.25, 0.5, 0.433], [-0.25, 0.5, 0.433], [-0.5, 0.5, 0], [-0.25, 0.5, -0.433], [0.25, 0.5, -0.433], [0.5, -0.5, 0], [0.25, -0.5, 0.433], [-0.25, -0.5, 0.433], [-0.5, -0.5, 0], [-0.25, -0.5, -0.433], [0.25, -0.5, -0.433]], [[6, 5, 4, 3, 2, 1], [7, 8, 9, 10, 11, 12], [1, 2, 8, 7], [2, 3, 9, 8], [3, 4, 10, 9], [4, 5, 11, 10], [5, 6, 12, 11], [6, 1, 7, 12]], \"#ffd166\");\n"
                                  "    oje.setFaceCurve(\"hex\", 1, 0.5, 2);\n}\n");
                      if (tl) tl(0, "pillow"); stPump(800);
                      _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-shapes.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                      typedef int (*MlMenu)(int); MlMenu mn = (MlMenu)(void *)GetProcAddress(mm, "modellist_menu"); if (mn) mn(1); stPump(600);
                      _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-addmenu.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p); if (mn) mn(0);
                      typedef char *(*MlOut)(int); typedef void (*MlFree)(void *); MlOut co = (MlOut)(void *)GetProcAddress(mm, "modellist_code_out"); MlFree cf = (MlFree)(void *)GetProcAddress(mm, "modellist_free");
                      int c1 = 0, c2 = 0, c3 = 0; char *cs = co ? co(1) : NULL; if (cs) { const char *q; for (q = cs; (q = strstr(q, ".setShape(")); q++) c1++; for (q = cs; (q = strstr(q, ".setFaceCurve(")); q++) c2++; for (q = cs; (q = strstr(q, ".setLathe(")); q++) c3++; if (cf) cf(cs); }
                      logLine(L"[selftest] modellist shapes nodes=%d setShape=%d setFaceCurve=%d setLathe=%d", ns, c1, c2, c3); 
                      {   /* Blender 단축키: G X 2 Enter · Shift+D Z 1 · R Y 90 · Ctrl+Z · Ctrl+Shift+Z · H · Alt+H · 그림 (옮기는 중 · F1 표) */
                          typedef int (*MlKey)(int, int); typedef double (*MlVal)(const char *, int); typedef int (*MlCnt)(void);
                          MlKey ky = (MlKey)(void *)GetProcAddress(mm, "modellist_key"); MlVal vl = (MlVal)(void *)GetProcAddress(mm, "modellist_val"); MlCnt cn = (MlCnt)(void *)GetProcAddress(mm, "modellist_count");
                          if (ky && vl && cn) {
                              if (tl) tl(0, "pillow"); double x0 = vl("pillow", 0), z0 = vl("pillow", 2); int n0 = cn();
                              ky('G', 0); ky('X', 0); ky('2', 0); ky(VK_RETURN, 0); double gx = vl("pillow", 0) - x0;
                              ky('D', 2); ky('Z', 0); ky('1', 0); ky(VK_RETURN, 0); int n1 = cn(); double dz = vl("pillow1", 2) - z0;
                              ky('R', 0); ky('Y', 0); ky('9', 0); ky('0', 0); ky(VK_RETURN, 0); double ry = vl("pillow1", 4);
                              ky('Z', 1); double ru = vl("pillow1", 4); ky('Z', 3); double rr = vl("pillow1", 4);
                              ky('H', 0); int nh = cn(); ky('H', 4); int ns2 = cn();
                              ky('G', 0); ky('X', 0); ky('1', 0); ky(VK_OEM_PERIOD, 0); ky('5', 0); stPump(500);
                              _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-keys.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                              ky(VK_ESCAPE, 0); double esc = vl("pillow1", 0) - vl("pillow", 0);
                              ky(VK_F1, 0); stPump(500); _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-help.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p); ky(VK_F1, 0);
                              logLine(L"[selftest] modellist keys g=%.2f dup=%d dz=%.2f rot=%.1f undo=%.1f redo=%.1f hide=%d show=%d esc=%.2f", gx, (n1 % 1000) - (n0 % 1000), dz, ry, ru, rr, nh / 1000, ns2 / 1000, esc);
                          } else logLine(L"[selftest] modellist keys missing");
                      } }
                  {   /* 2D (DisPlayer · colliders 코드 → 2D 로 바뀜 · 전체화면 강제) */
                      int n2 = in("Use DisPlayer call dis;\nUse colliders call col;\nrun{\n    dis.setupObject();\n    dis.setObject([0, -150], \"floor\", [600, 20], \"#3a4152\");\n    col.setCollider([0, -150], [600, 20], \"floor\", 0, false);\n"
                                  "    dis.setObject([-80, 20], \"plank\", [160, 30], \"#ffd166\");\n    col.setCollider([-80, 20], [160, 30], \"plank\", 0.3, true);\n    col.setCenter(\"plank\", [30, 0]);\n    dis.rotateObj(\"plank\", 20, 0);\n"
                                  "    dis.setObjCyl([150, 60], \"ball\", 40, \"#4de2b4\");\n    dis.setObjPlg([-250, -100], [-150, -100], [-200, -20], \"tri\", \"#ff5d8f\");\n}\n");
                      if (tl) tl(2, "plank"); stPump(800);
                      _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-2d.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                      logLine(L"[selftest] modellist 2d nodes=%d full=%d", n2, SIDEMAX);
                      typedef void (*MlDim)(int); MlDim dm = (MlDim)(void *)GetProcAddress(mm, "modellist_dim"); if (dm) dm(0); if (tl) tl(0, "bot"); }
                  logLine(L"[selftest] modellist nodes=%d full=%d log=%d", n, SIDEMAX, IsWindowVisible(hLog) ? 1 : 0);
                  SIDEMAX = 0; layout(); viewSync(); } }
            { int lk = -1; for (int k = 0; k < NPLS; k++) if (!wcscmp(PLS[k].title, L"LayerCake")) lk = k;   /* LayerCake (2D ModelList · shots.yml 이 켬) — 층 (setObjLayer) 이 코드로 왔다 갔다 하는지 */
              typedef int (*LcIn)(const char *); HMODULE lm = phPlugin(L"layercake"); LcIn lin = lm ? (LcIn)(void *)GetProcAddress(lm, "modellist_code_in") : NULL;
              if (lk >= 0 && lin) {
                  int n = lin("Use DisPlayer call dis;\nrun{\n    dis.setupObject();\n    dis.setObject([0, -150], \"floor\", [600, 20], \"#3a4152\");\n    dis.setObject([-80, 20], \"back\", [260, 160], \"#4a90d9\");\n"
                              "    dis.setObject([-20, 0], \"front\", [160, 120], \"#ffd166\");\n    dis.setObjLayer(\"back\", 2);\n    dis.setObjCyl([150, 60], \"ball\", 40, \"#4de2b4\");\n}\n");
                  SIDEON = lk; SIDEMAX = 0; layout(); viewSync(); stPump(800);
                  typedef int (*LcTool)(int, const char *); LcTool lt = (LcTool)(void *)GetProcAddress(lm, "modellist_tool"); if (lt) lt(0, "back"); stPump(600);
                  _snwprintf(p, MAX_PATH + 8, L"%ls-layercake.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
                  typedef char *(*LcOut)(int); typedef void (*LcFree)(void *); LcOut lo = (LcOut)(void *)GetProcAddress(lm, "modellist_code_out"); LcFree lf = (LcFree)(void *)GetProcAddress(lm, "modellist_free");
                  char *cs = lo ? lo(1) : NULL; int lay = cs && strstr(cs, ".setObjLayer(\"back\", 2)") ? 1 : 0; if (cs && lf) lf(cs);
                  logLine(L"[selftest] layercake nodes=%d layer=%d full=%d", n, lay, SIDEMAX);
                  if (lt) lt(0, NULL); SIDEMAX = 0; layout(); viewSync(); } }
            SIDEON = keepS; layout(); stPump(100); }
        if (NPTH) {   /* 플러그인 테마 (API 2 · shots.yml 이 forest 예제를 켬) — 주 창 + 설정 「표시」 탭 */
            wcscpy(PTSEL, PTH[0].name); applyTheme(); stPump(300);
            _snwprintf(p, MAX_PATH + 8, L"%ls-ptheme.bmp", SELFOUT); p[MAX_PATH + 7] = 0; saveShot(p);
            { DlgCtx cp = {0, 0, setCmd}; sTab = 0; shotDialog(buildSettings(&cp), L"set-ptheme"); }
            PTSEL[0] = 0; applyTheme(); }
        { int keep = CFG.mono; const wchar_t *nm[3] = {NULL, L"dark", L"light"};   /* 테마 그림 (설정은 저장하지 않음) */
          for (int t = 1; t <= 2; t++) { CFG.mono = t; applyTheme(); MSG mm; DWORD t0 = GetTickCount(); while (GetTickCount() - t0 < 300) { while (PeekMessageW(&mm, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&mm); DispatchMessageW(&mm); } Sleep(20); }
              _snwprintf(p, MAX_PATH + 8, L"%ls-%ls.bmp", SELFOUT, nm[t]); p[MAX_PATH + 7] = 0; saveShot(p);
              if (t == 2) { DlgCtx c3 = {0, 0, setCmd}; sTab = 1; shotDialog(buildSettings(&c3), L"set-light"); sTab = 0; } }
          CFG.mono = keep; applyTheme(); }
        int Lg = GetWindowTextLengthW(hLog); wchar_t *w = malloc((Lg + 1) * sizeof(wchar_t)); GetWindowTextW(hLog, w, Lg + 1);
        DWORD m; char *b = wideToUtf8(w, &m); _snwprintf(p, MAX_PATH + 8, L"%ls.log", SELFOUT); p[MAX_PATH + 7] = 0; writeFileA(p, b, m); free(w); free(b);
        for (int i = 0; i < NDOCS; i++) DOCS[i].dirty = 0;
        DestroyWindow(hMain); return; }
    }
}
/* ================= 메뉴 막대 (파일 · 편집 · 보기 · 설정 · 0.9.6) =================
 *   요즘 프로그램처럼 맨 위 왼쪽에 네 단어 — 파일 · 편집 · 보기 = 내림 메뉴 (열린 채로 옆 단어에 마우스를 올리거나 ← → 를 누르면 옆 메뉴로) · 설정 = 설정 창
 *   예전 ☰ 메뉴의 항목은 모두 파일 메뉴로 옮김 (API 2 menuHide 도 그대로 · 플러그인 명령도 파일 메뉴 아래) */
static HFONT mkFont(int px, int weight, const wchar_t *face);
enum { ID_E_UNDO = 1000, ID_E_REDO, ID_E_CUT, ID_E_COPY, ID_E_PASTE, ID_E_SELALL, ID_E_CLIP, ID_E_FIND, ID_E_REPL, ID_E_GOTO, ID_E_DUP, ID_E_DELLN, ID_E_UP, ID_E_DOWN, ID_E_COMMENT, ID_E_INDENT, ID_E_OUTDENT,
       ID_V_ZIN = 1040, ID_V_ZOUT, ID_V_ZRESET, ID_V_PROJ, ID_V_LOG, ID_V_FULL,
       ID_V_TH0 = 1060,   /* + 테마 번호 (0 기본 · 1 다크 · 2 라이트 · 3 + k = 플러그인 테마) */
       ID_F_REOPEN = 1100, ID_F_CLOSETAB, ID_F_RECENT, ID_F_EXIT, ID_MB_LAST = 1199 };
static int MBCUR = -1, MBNEXT = -1, MBLASTI = -1; static HHOOK MBHOOK; static DWORD MBSHUT;
static int mbarIsOpen(HWND b) { return MBCUR >= 0 && hBtn[B_MFILE + MBCUR] == b; }
static LRESULT CALLBACK mbarHook(int code, WPARAM wp, LPARAM lp) {
    if (code == MSGF_MENU && MBCUR >= 0) {
        MSG *m = (MSG *)lp;
        if (m->message == WM_MOUSEMOVE) {
            POINT p; GetCursorPos(&p);
            for (int i = 0; i < 3; i++) if (i != MBCUR) { RECT r; GetWindowRect(hBtn[B_MFILE + i], &r); if (PtInRect(&r, p)) { MBNEXT = i; EndMenu(); break; } }
        }
        else if (m->message == WM_KEYDOWN && (m->wParam == VK_LEFT || m->wParam == VK_RIGHT)) { MBNEXT = (MBCUR + (m->wParam == VK_RIGHT ? 1 : 2)) % 3; EndMenu(); }
    }
    return CallNextHookEx(MBHOOK, code, wp, lp);
}
/* ---- 코드 칸 도우미 (RichEdit: 줄 바꿈 = \r 한 칸) ---- */
static int edWritable(void) { return CURD >= 0 && !DOCS[CURD].ro && !DOCS[CURD].kind && IsWindowVisible(hEdit); }
static LONG edLen(void) { GETTEXTLENGTHEX gl = {GTL_NUMCHARS | GTL_PRECISE, 1200}; return (LONG)SendMessageW(hEdit, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0); }
static wchar_t *edRange(LONG a, LONG b) { if (b < a) b = a; wchar_t *w = malloc((b - a + 2) * sizeof(wchar_t)); TEXTRANGEW tr = {{a, b}, w}; int n = b > a ? (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr) : 0; w[n > 0 ? n : 0] = 0; return w; }
static int edLine(LONG cp) { return (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cp); }
static LONG edLineStart(int l) { LONG c = l < (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0) ? (LONG)SendMessageW(hEdit, EM_LINEINDEX, l, 0) : -1; return c < 0 ? edLen() : c; }
/* 선택이 걸친 줄 [l0, l1] · 글자 [a, b) (마지막 줄의 줄 바꿈까지 · 글 끝 줄이면 없음) */
static void edSelLines(CHARRANGE *cr, int *l0, int *l1, LONG *a, LONG *b) {
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)cr);
    *l0 = edLine(cr->cpMin); LONG e = cr->cpMax;
    if (cr->cpMax > cr->cpMin && edLineStart(edLine(cr->cpMax)) == cr->cpMax) e--;   /* 다음 줄 첫머리까지 고른 것 = 그 줄은 빼고 */
    *l1 = edLine(e); if (*l1 < *l0) *l1 = *l0;
    *a = edLineStart(*l0); *b = edLineStart(*l1 + 1);
}
static void edReplace(LONG a, LONG b, const wchar_t *t, LONG s0, LONG s1) {   /* [a, b) → t (되돌리기 한 번) · 그 뒤 선택 [s0, s1) */
    CHARRANGE r = {a, b}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&r); SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)t);
    CHARRANGE s = {s0, s1}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&s); SendMessageW(hEdit, EM_SCROLLCARET, 0, 0);
}
static void edDup(void) {   /* 줄 복제 (Ctrl+D): 고른 줄들을 바로 아래에 한 번 더 · 선택은 새 줄로 */
    if (!edWritable()) return;
    CHARRANGE cr; int l0, l1; LONG a, b; edSelLines(&cr, &l0, &l1, &a, &b);
    wchar_t *t = edRange(a, b); size_t n = wcslen(t); wchar_t *ins = malloc((n + 2) * sizeof(wchar_t));
    if (n && t[n - 1] == L'\r') wcscpy(ins, t); else { ins[0] = L'\r'; wcscpy(ins + 1, t); }
    LONG add = (LONG)wcslen(ins); edReplace(b, b, ins, cr.cpMin + add, cr.cpMax + add); free(ins); free(t);
}
static void edDelLines(void) {   /* 줄 삭제 (Ctrl+Shift+K) */
    if (!edWritable()) return;
    CHARRANGE cr; int l0, l1; LONG a, b; edSelLines(&cr, &l0, &l1, &a, &b);
    wchar_t *t = edRange(a, b); size_t n = wcslen(t); LONG da = a, caret = a;
    if (!(n && t[n - 1] == L'\r') && a > 0) { da = a - 1; caret = edLineStart(l0 - 1); }   /* 글 끝 줄 = 앞 줄의 줄 바꿈을 지움 */
    free(t); edReplace(da, b, L"", caret, caret);
}
static void edMove(int dir) {   /* 줄 위로 · 아래로 (Alt+↑ · Alt+↓) */
    if (!edWritable()) return;
    CHARRANGE cr; int l0, l1; LONG a, b; edSelLines(&cr, &l0, &l1, &a, &b);
    if (dir < 0) {
        if (l0 == 0) return;
        LONG pa = edLineStart(l0 - 1); wchar_t *T = edRange(a, b), *P = edRange(pa, a); size_t tn = wcslen(T), pn = wcslen(P);
        wchar_t *o = malloc((tn + pn + 2) * sizeof(wchar_t));
        if (tn && T[tn - 1] == L'\r') { wcscpy(o, T); wcscat(o, P); }
        else { wcscpy(o, T); wcscat(o, L"\r"); wcsncat(o, P, pn ? pn - 1 : 0); }   /* 옮기는 줄이 글 끝 = 줄 바꿈 자리를 바꿈 */
        edReplace(pa, b, o, cr.cpMin - (LONG)pn, cr.cpMax - (LONG)pn); free(o); free(T); free(P);
    } else {
        if (b >= edLen()) return;
        LONG nb = edLineStart(l1 + 2); wchar_t *T = edRange(a, b), *N = edRange(b, nb); size_t tn = wcslen(T), nn = wcslen(N);
        int nl = nn && N[nn - 1] == L'\r'; wchar_t *o = malloc((tn + nn + 2) * sizeof(wchar_t));
        if (nl) { wcscpy(o, N); wcscat(o, T); } else { wcscpy(o, N); wcscat(o, L"\r"); wcsncat(o, T, tn ? tn - 1 : 0); }
        LONG sh = (LONG)nn + (nl ? 0 : 1); edReplace(a, nb, o, cr.cpMin + sh, cr.cpMax + sh); free(o); free(T); free(N);
    }
}
/* 줄마다 고치기: fn(줄, 길이, 출력) → 고친 줄 · 고른 줄 전체가 한 번에 바뀜 (되돌리기 한 번) */
static void edEachLine(int mode, const wchar_t *mk) {   /* mode 0 = 주석 켜기/끄기 (mk) · 1 = 들여쓰기 · 2 = 내어쓰기 */
    if (!edWritable()) return;
    CHARRANGE cr; int l0, l1; LONG a, b; edSelLines(&cr, &l0, &l1, &a, &b);
    wchar_t *t = edRange(a, b); size_t n = wcslen(t); if (n && t[n - 1] == L'\r') t[--n] = 0;
    size_t mkn = mk ? wcslen(mk) : 0;
    int allc = 1, any = 0, mind = 1 << 30;   /* 주석: 빈 줄이 아닌 모든 줄이 mk 로 시작하면 끔 · 아니면 가장 얕은 들여쓰기 자리에 넣음 */
    for (size_t i = 0; i <= n;) { size_t e = i; while (e < n && t[e] != L'\r') e++; size_t k = i; while (k < e && (t[k] == L' ' || t[k] == L'\t')) k++;
        if (k < e) { any = 1; if ((int)(k - i) < mind) mind = (int)(k - i); if (!(mode == 0 && e - k >= mkn && !wcsncmp(t + k, mk, mkn))) allc = 0; } i = e + 1; }
    if (mode == 0 && !any) { free(t); return; }
    wchar_t *o = malloc((n * 2 + (size_t)(l1 - l0 + 1) * (mkn + 6) + 8) * sizeof(wchar_t)); size_t on = 0; LONG d0 = 0;
    for (size_t i = 0; i <= n;) {
        size_t e = i; while (e < n && t[e] != L'\r') e++; size_t k = i; while (k < e && (t[k] == L' ' || t[k] == L'\t')) k++;
        size_t lo = on; int blank = k == e;
        if (mode == 0 && !blank) {
            if (allc) { wmemcpy(o + on, t + i, k - i); on += k - i; size_t s = k + mkn; if (s < e && t[s] == L' ') s++; wmemcpy(o + on, t + s, e - s); on += e - s; }
            else { wmemcpy(o + on, t + i, mind); on += mind; wmemcpy(o + on, mk, mkn); on += mkn; o[on++] = L' '; wmemcpy(o + on, t + i + mind, e - i - mind); on += e - i - mind; }
        } else if (mode == 1 && !blank) { for (int s = 0; s < 4; s++) o[on++] = L' '; wmemcpy(o + on, t + i, e - i); on += e - i; }
        else if (mode == 2) { size_t c = 0; if (i < e && t[i] == L'\t') c = 1; else while (c < 4 && i + c < e && t[i + c] == L' ') c++; wmemcpy(o + on, t + i + c, e - i - c); on += e - i - c; }
        else { wmemcpy(o + on, t + i, e - i); on += e - i; }
        if (i == (size_t)(cr.cpMin - a) || (i < (size_t)(cr.cpMin - a) && (size_t)(cr.cpMin - a) <= e)) d0 = (LONG)(on - lo) - (LONG)(e - i);   /* 커서 줄이 늘어난 만큼 */
        if (e < n) o[on++] = L'\r'; i = e + 1;
    }
    o[on] = 0;
    if (cr.cpMin == cr.cpMax) { LONG c = cr.cpMin + d0; if (c < a) c = a; edReplace(a, a + (LONG)n, o, c, c); }   /* 선택 없음 = 커서 자리 유지 */
    else edReplace(a, a + (LONG)n, o, a, a + (LONG)on);
    free(o); free(t);
}
static void edComment(void) {
    if (CURD < 0) return; int lg = langOf(DOCS[CURD].path);
    if (lg == LG_JSON || lg == LG_PLAIN || lg == LG_MD) return;
    edEachLine(0, lg == LG_PY ? L"#" : lg == LG_BAT ? L"REM" : L"//");
}
static void cmdGoto(void) {
    if (CURD < 0 || DOCS[CURD].kind) return;
    int n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0); wchar_t ttl[96], t[MAX_PATH]; _snwprintf(ttl, 96, T(S_GOTO_ASK), n); ttl[95] = 0;
    CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr); wchar_t cur[16]; _snwprintf(cur, 16, L"%d", edLine(cr.cpMax) + 1); cur[15] = 0;
    if (!inputBox(ttl, cur, t)) return;
    int l = _wtoi(t); if (l < 1) l = 1; if (l > n) l = n;
    LONG c = edLineStart(l - 1); CHARRANGE s = {c, c}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&s); SendMessageW(hEdit, EM_SCROLLCARET, 0, 0); SetFocus(hEdit);
}
static void reopenClosed(void) {
    while (NCLOSED > 0) { wchar_t p[MAX_PATH]; wcscpy(p, CLOSED[--NCLOSED]); if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) { openFile(p, 0); return; } }
}
/* ---- 클립보드 기록 (편집 → 클립보드 기록 · Ctrl+Shift+V): Dev. 가 켜져 있는 동안 복사된 글자 (24개 · 메모리에만) ---- */
#define NCLIPMAX 24
static wchar_t *CLIPH[NCLIPMAX]; static int NCLIP, CLIPSEL = -1;
static void clipGrab(void) {
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(hMain)) return;
    HANDLE g = GetClipboardData(CF_UNICODETEXT); const wchar_t *s = g ? (const wchar_t *)GlobalLock(g) : NULL;
    if (s && s[0]) {
        size_t n = wcslen(s); if (n > 65536) n = 65536;
        int hit = -1; for (int i = 0; i < NCLIP; i++) if (wcslen(CLIPH[i]) == n && !wcsncmp(CLIPH[i], s, n)) { hit = i; break; }
        if (hit >= 0) { wchar_t *x = CLIPH[hit]; memmove(CLIPH + 1, CLIPH, hit * sizeof *CLIPH); CLIPH[0] = x; }   /* 같은 글 = 맨 위로 */
        else {
            wchar_t *c = malloc((n + 1) * sizeof(wchar_t));
            if (c) { wmemcpy(c, s, n); c[n] = 0; if (NCLIP == NCLIPMAX) free(CLIPH[--NCLIP]); memmove(CLIPH + 1, CLIPH, NCLIP * sizeof *CLIPH); CLIPH[0] = c; NCLIP++; }
        }
    }
    if (s) GlobalUnlock(g);
    CloseClipboard();
}
static int clipCmd(HWND d, int id, int code) {
    HWND lb = GetDlgItem(d, ID_D_FIRST + 95);
    if ((id == ID_D_FIRST + 95 && code == LBN_DBLCLK) || id == IDOK) { CLIPSEL = (int)SendMessageW(lb, LB_GETCURSEL, 0, 0); return CLIPSEL >= 0; }
    if (id == ID_D_FIRST + 96) { for (int i = 0; i < NCLIP; i++) free(CLIPH[i]); NCLIP = 0; SendMessageW(lb, LB_RESETCONTENT, 0, 0); SetDlgItemTextW(d, ID_D_FIRST + 97, T(S_CLIP_NONE)); }
    return 0;
}
static void cmdClip(void) {
    DlgCtx c = {0, 0, clipCmd}; int W = SC(600), M = SC(20), LH = SC(300);
    HWND d = dlgNew(T(S_E_CLIP), W, SC(420), &c);
    HWND hint = dlgLabel(d, M, SC(14), W - 2 * M, SC(22), NCLIP ? T(S_CLIP_HINT) : T(S_CLIP_NONE), 1); SetWindowLongPtrW(hint, GWLP_ID, ID_D_FIRST + 97);
    HWND lb = CreateWindowExW(0, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_BORDER | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, M, SC(44), W - 2 * M, LH, d, (HMENU)(INT_PTR)(ID_D_FIRST + 95), GetModuleHandleW(NULL), NULL);
    SendMessageW(lb, WM_SETFONT, (WPARAM)hFontLog, TRUE); SendMessageW(lb, LB_SETITEMHEIGHT, 0, SC(24)); darkScroll(lb);
    for (int i = 0; i < NCLIP; i++) {   /* 한 줄로: 줄 바꿈 = ⏎ · 탭 = 빈칸 · 길면 … */
        wchar_t one[164]; int k = 0; const wchar_t *p = CLIPH[i];
        for (; *p && k < 150; p++) { if (*p == L'\n' && p > CLIPH[i] && p[-1] == L'\r') continue; one[k++] = (*p == L'\r' || *p == L'\n') ? L'⏎' : *p == L'\t' ? L' ' : *p; }
        if (*p) one[k++] = L'…'; one[k] = 0; SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)one);
    }
    if (NCLIP) SendMessageW(lb, LB_SETCURSEL, 0, 0);
    int y = SC(44) + LH + SC(14);
    dlgButton(d, ID_D_FIRST + 96, M, y, SC(120), SC(30), T(S_CLIP_CLEAR), BS_J_PLAIN);
    dlgButton(d, IDCANCEL, W - M - SC(110) * 2 - SC(8), y, SC(110), SC(30), T(S_CLOSE), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(110), y, SC(110), SC(30), T(S_E_PASTE), BS_J_PRIMARY);
    dlgFit(d, y + SC(30) + SC(16));
    CLIPSEL = -1; int r = dlgRun(d, &c, lb);
    if (r != IDCANCEL && CLIPSEL >= 0 && CLIPSEL < NCLIP && edWritable()) {
        size_t n = wcslen(CLIPH[CLIPSEL]); wchar_t *t = malloc((n + 1) * sizeof(wchar_t)); size_t o = 0;
        for (size_t i = 0; i < n; i++) { if (CLIPH[CLIPSEL][i] == L'\n' && i && CLIPH[CLIPSEL][i - 1] == L'\r') continue; t[o++] = CLIPH[CLIPSEL][i] == L'\n' ? L'\r' : CLIPH[CLIPSEL][i]; }   /* \r\n · \n → \r (RichEdit 줄 바꿈) */
        t[o] = 0; SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)t); free(t);
    }
    if (IsWindowVisible(hEdit)) SetFocus(hEdit);
}
/* 코드 글꼴을 다시 만들어 편집기 전체에 (크기 · 글꼴 이름 바꿀 때) — FACECHG = 이름도 바꿈 */
static int FACECHG;
static void codeFontApply(int face) {
    FACECHG = face;
    HFONT old = hFontCode; hFontCode = mkFont(14 * ZOOM / 100, FW_NORMAL, CODEFACE);
    SendMessageW(hAc, WM_SETFONT, (WPARAM)hFontCode, FALSE);
    int ro = (GetWindowLongPtrW(hEdit, GWL_STYLE) & ES_READONLY) != 0; if (ro) SendMessageW(hEdit, EM_SETREADONLY, FALSE, 0);
    DWORD em = (DWORD)SendMessageW(hEdit, EM_SETEVENTMASK, 0, 0); long fz = 0; COLORING = 1;
    if (TDOC) { TDOC->lpVtbl->Undo(TDOC, tomSuspend, NULL); TDOC->lpVtbl->Freeze(TDOC, &fz); }   /* 되돌리기 기록에 남기지 않음 */
    SendMessageW(hEdit, WM_SETFONT, (WPARAM)hFontCode, FALSE);
    if (TDOC) {
        ITextRange *r = NULL;
        if (SUCCEEDED(TDOC->lpVtbl->Range(TDOC, 0, edLen() + 1, &r)) && r) {
            ITextFont *f = NULL; if (SUCCEEDED(r->lpVtbl->GetFont(r, &f)) && f) { f->lpVtbl->SetSize(f, 10.5f * ZOOM / 100); if (FACECHG) f->lpVtbl->SetName(f, (BSTR)CODEF_B.s); f->lpVtbl->Release(f); }
            ITextPara *p = NULL; if (SUCCEEDED(r->lpVtbl->GetPara(r, &p)) && p) { p->lpVtbl->SetLineSpacing(p, 4 /* tomLineSpaceExactly */, 16.5f * ZOOM / 100); p->lpVtbl->Release(p); }
            r->lpVtbl->Release(r);
        }
        TDOC->lpVtbl->Unfreeze(TDOC, &fz); TDOC->lpVtbl->Undo(TDOC, tomResume, NULL);
    }
    COLORING = 0; SendMessageW(hEdit, EM_SETEVENTMASK, 0, em); if (ro) SendMessageW(hEdit, EM_SETREADONLY, TRUE, 0);
    DeleteObject(old); layout(); recolor(); InvalidateRect(hGut, NULL, FALSE);
    if (face) { HFONT ol = hFontLog; hFontLog = mkFont(13, FW_NORMAL, CODEFACE); SendMessageW(hLog, WM_SETFONT, (WPARAM)hFontLog, TRUE); DeleteObject(ol); }
    FACECHG = 0;
}
/* ---- 글자 크기 (보기 → 글자 크게 · 작게 · 원래 크기 · Ctrl+= · Ctrl+- · Ctrl+0 · Ctrl+휠): 코드 칸 · 자동완성 · 줄 번호 ---- */
static void zoomSet(int z) {
    if (z < 50) z = 50; if (z > 300) z = 300; if (z == ZOOM) { status(T(S_ZOOMED), ZOOM); return; }
    ZOOM = z; cfgSave(); codeFontApply(0);
    status(T(S_ZOOMED), ZOOM);
}
static void themePick(int t) {
    if (t < 3) { CFG.mono = t; PTSEL[0] = 0; } else if (t - 3 < NPTH) wcscpy(PTSEL, PTH[t - 3].name); else return;
    cfgSave(); applyTheme();
}
static int FULLS; static WINDOWPLACEMENT FULLWP;
static void fullToggle(void) {   /* 전체 화면 (F11 · 디버거로 멈춘 동안은 F11 = 들어가기) */
    DWORD st = (DWORD)GetWindowLongW(hMain, GWL_STYLE);
    if (!FULLS) {
        MONITORINFO mi; mi.cbSize = sizeof mi; FULLWP.length = sizeof FULLWP;
        if (!GetWindowPlacement(hMain, &FULLWP) || !GetMonitorInfoW(MonitorFromWindow(hMain, MONITOR_DEFAULTTONEAREST), &mi)) return;
        SetWindowLongW(hMain, GWL_STYLE, st & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(hMain, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        FULLS = 1;
    } else {
        SetWindowLongW(hMain, GWL_STYLE, st | WS_OVERLAPPEDWINDOW); SetWindowPlacement(hMain, &FULLWP);
        SetWindowPos(hMain, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        FULLS = 0;
    }
}
/* ---- 경로 끌어다 놓기: 탐색기 (프로젝트 · Windows) 의 파일을 코드에 놓으면 그 자리에 프로젝트 기준 경로 ("img/a.png")
 *      놓은 곳이 "…" 안이면 그 따옴표 안을 경로로 바꿈 (경로 칸 자동완성) · 아니면 "경로" 를 넣음 ---- */
static void relPath(const wchar_t *full, wchar_t *out) {
    size_t n = wcslen(PROJ);
    if (n && !_wcsnicmp(full, PROJ, n) && (full[n] == L'\\' || full[n] == L'/' || !full[n])) wcscpy(out, full + n + (full[n] ? 1 : 0)); else wcscpy(out, full);
    for (wchar_t *p = out; *p; p++) if (*p == L'\\') *p = L'/';
}
static int edPathAt(LONG at, const wchar_t *full) {
    if (!edWritable() || !full[0]) return 0;
    wchar_t rel[MAX_PATH]; relPath(full, rel); LONG rn = (LONG)wcslen(rel);
    int l = edLine(at); LONG ls = edLineStart(l), le = edLineStart(l + 1); wchar_t *t = edRange(ls, le); int n = (int)wcslen(t), k = (int)(at - ls);
    int qs = -1, qe = -1;
    for (int i = 0; i < n; i++) {
        if (t[i] == L'/' && i + 1 < n && t[i + 1] == L'/') break;   /* 주석 */
        if (t[i] != L'"') continue;
        int j = i + 1; while (j < n && t[j] != L'"' && t[j] != L'\r') { if (t[j] == L'\\' && j + 1 < n) j++; j++; }
        if (k > i && k <= j && j < n && t[j] == L'"') { qs = i; qe = j; break; }
        i = j;
    }
    if (qs >= 0) edReplace(ls + qs + 1, ls + qe, rel, ls + qs + 1 + rn, ls + qs + 1 + rn);
    else edReplace(at, at, rel, at + rn, at + rn);   /* 따옴표 밖 = 경로만 (따옴표는 붙이지 않음) */
    free(t); SetFocus(hEdit); status(T(S_PATHIN), rel); return 1;
}
static int edDropPath(const wchar_t *full, POINT sp) {   /* sp = 화면 좌표 · 코드 칸 위가 아니면 0 */
    if (WindowFromPoint(sp) != hEdit) return 0;
    POINT cp = sp; ScreenToClient(hEdit, &cp); POINTL pl = {cp.x, cp.y};
    return edPathAt((LONG)SendMessageW(hEdit, EM_CHARFROMPOS, 0, (LPARAM)&pl), full);
}
/* Windows 탐색기에서 끌어온 파일 · 폴더 → 프로젝트의 그 폴더로 복사 (같은 이름이면 Windows 가 물어봄) · 복사한 곳 (dst) */
static int copyInto(const wchar_t *src, const wchar_t *dir, wchar_t *dst) {
    _snwprintf(dst, MAX_PATH, L"%ls\\%ls", dir, baseName(src)); dst[MAX_PATH - 1] = 0;
    size_t n = wcslen(PROJ); if (!_wcsnicmp(src, PROJ, n) && (src[n] == L'\\' || !src[n])) { wcscpy(dst, src); return 1; }   /* 이미 프로젝트 안 = 그대로 */
    wchar_t from[MAX_PATH + 2], to[MAX_PATH + 2]; ZeroMemory(from, sizeof from); ZeroMemory(to, sizeof to); wcsncpy(from, src, MAX_PATH - 1); wcsncpy(to, dir, MAX_PATH - 1);
    SHFILEOPSTRUCTW op; ZeroMemory(&op, sizeof op); op.hwnd = hMain; op.wFunc = FO_COPY; op.pFrom = from; op.pTo = to; op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMMKDIR;
    return SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted;
}
static void dropFiles(HDROP hd, int toEdit, LONG cp) {   /* toEdit = 코드 칸 (cp = 글자 자리) · 아니면 놓은 곳 (탐색기 폴더 · 그 밖 = 프로젝트 최상위) */
    UINT cnt = DragQueryFileW(hd, 0xFFFFFFFF, NULL, 0); POINT dp = {0, 0}; DragQueryPoint(hd, &dp); ClientToScreen(hMain, &dp);
    int copied = 0; wchar_t last[MAX_PATH] = L"";
    for (UINT i = 0; i < cnt; i++) {
        wchar_t f[MAX_PATH]; DragQueryFileW(hd, i, f, MAX_PATH); size_t L = wcslen(f);
        if (L > 4 && !_wcsicmp(f + L - 4, L".jbp")) { if (plInstallJbp(hMain, f) == 2) { plSaveList(); cfgSave(); PostMessageW(hMain, WM_APP + 77, 0, 0); } continue; }   /* .jbp = 플러그인 설치 · 2 = 쓰던 것의 새 판 → 다시 엶 */
        if (!PROJ[0]) continue;
        wchar_t dir[MAX_PATH]; wcscpy(dir, PROJ);
        if (!toEdit && WindowFromPoint(dp) == hTree) { POINT tp = dp; ScreenToClient(hTree, &tp); dropTarget(tp, dir); if (!dir[0]) wcscpy(dir, PROJ); }
        wchar_t dst[MAX_PATH]; if (!copyInto(f, dir, dst)) continue;
        if (_wcsicmp(dst, f)) { copied++; wcscpy(last, dst); }
        if (toEdit) { edPathAt(cp, dst); cp += 0; toEdit = 0; }   /* 코드에는 첫 파일만 */
    }
    if (copied) { treeReload(); status(T(S_COPIEDIN), baseName(last)); }
}
static HMENU mbarBuild(int i) {
    HMENU m = menuNew(); int p = PROJ[0] != 0, run = childProc != NULL, ed = edWritable(), tx = CURD >= 0 && !DOCS[CURD].kind;
#define MADD(k, id, ic, tx_, ky, ck) if (!MHIDE[k]) menuAdd(m, id, ic, tx_, ky, ck)   /* API 2 menuHide */
    if (i == 0) {   /* 파일 */
        MADD(JDH_M_NEWFILE, ID_C_NEWFILE, L"+", T(S_NEWFILE), L"Ctrl+N", 0);
        MADD(JDH_M_NEWPROJECT, ID_C_NEWP, L"", T(S_NEWP), L"Ctrl+Shift+N", 0);
        MADD(JDH_M_OPEN, ID_C_OPEN, L"", T(S_OPEN), L"Ctrl+O", 0);
        menuAdd(m, ID_F_RECENT, L"", T(S_F_RECENT), NULL, 0);
        menuSep(m);
        MADD(JDH_M_SAVE, ID_C_SAVE, L"", T(S_SAVE), L"Ctrl+S", 0);
        menuAdd(m, ID_F_CLOSETAB, L"", T(S_F_CLOSETAB), L"Ctrl+W", 0);
        menuAdd(m, ID_F_REOPEN, L"", T(S_F_REOPEN), L"Ctrl+Shift+T", 0);
        MADD(JDH_M_CLOSEPROJECT, ID_C_CLOSEP, L"", T(S_CLOSEPROJ), NULL, 0);
        menuSep(m);
        menuAdd(m, ID_C_PICON, L"◆", T(S_PICON), NULL, 0);   /* EXE · APK · HTML · Dev. 표시 아이콘 */
        menuAdd(m, ID_M_IMPORT, L"⤓", T(S_IMPORT), NULL, 0); menuAdd(m, ID_M_ZIP, L"⇪", T(S_ZIP), NULL, 0);
        if (!MHIDE[JDH_M_CHECK] || !MHIDE[JDH_M_HTML] || !MHIDE[JDH_M_EXE] || !MHIDE[JDH_M_APK] || !MHIDE[JDH_M_CONSOLE]) menuSep(m);
        MADD(JDH_M_CHECK, ID_C_CHECK, L"✓", T(S_CHECK), L"F7", 0);
        MADD(JDH_M_HTML, ID_C_HTML, L"", T(S_M_HTML), NULL, 0);
        MADD(JDH_M_EXE, ID_C_EXE, L"", T(S_M_EXE), NULL, 0);
        MADD(JDH_M_APK, ID_C_APK, L"", T(S_M_APK), NULL, 0);
    MADD(JDH_M_CONSOLE, ID_C_CONSOLE, L"", T(S_M_CONSOLE), NULL, 0);
        if (!MHIDE[JDH_M_RUNASK] || !MHIDE[JDH_M_PORT] || !MHIDE[JDH_M_EXPLORE]) menuSep(m);
        MADD(JDH_M_RUNASK, ID_C_RUNASK, L"", T(S_RUNASK), NULL, CFG.askRun);
        MADD(JDH_M_PORT, ID_C_PORT, L"", T(S_PB_MENU), NULL, 0);
        MADD(JDH_M_EXPLORE, ID_C_EXPLORE, L"🔎", T(S_EXPLORE), NULL, 0);
        if (NPLC) { menuSep(m); for (int k = 0; k < NPLC; k++) menuAdd(m, ID_PL_FIRST + k, L"🧩", PLC[k].menu, PLC[k].keys, 0); }   /* 플러그인 명령 */
        menuSep(m); menuAdd(m, ID_F_EXIT, L"", T(S_F_EXIT), L"Alt+F4", 0);
        if (!p) { const int g[] = {ID_C_NEWFILE, ID_C_SAVE, ID_C_EXPLORE, ID_C_CLOSEP, ID_M_IMPORT, ID_M_ZIP, ID_C_PICON}; for (int k = 0; k < 7; k++) EnableMenuItem(m, g[k], MF_GRAYED); }
        if (!p || run) { const int g[] = {ID_C_CHECK, ID_C_HTML, ID_C_EXE, ID_C_APK, ID_C_CONSOLE}; for (int k = 0; k < 5; k++) EnableMenuItem(m, g[k], MF_GRAYED); }
        if (CURD < 0) EnableMenuItem(m, ID_F_CLOSETAB, MF_GRAYED);
        if (!NCLOSED) EnableMenuItem(m, ID_F_REOPEN, MF_GRAYED);
    } else if (i == 1) {   /* 편집 */
        menuAdd(m, ID_E_UNDO, L"↶", T(S_E_UNDO), L"Ctrl+Z", 0); menuAdd(m, ID_E_REDO, L"↷", T(S_E_REDO), L"Ctrl+Y", 0);
        menuSep(m);
        menuAdd(m, ID_E_CUT, L"", T(S_E_CUT), L"Ctrl+X", 0); menuAdd(m, ID_E_COPY, L"", T(S_E_COPY), L"Ctrl+C", 0); menuAdd(m, ID_E_PASTE, L"", T(S_E_PASTE), L"Ctrl+V", 0);
        menuAdd(m, ID_E_SELALL, L"", T(S_E_SELALL), L"Ctrl+A", 0); menuAdd(m, ID_E_CLIP, L"📋", T(S_E_CLIP), L"Ctrl+Shift+V", 0);
        menuSep(m);
        menuAdd(m, ID_E_FIND, L"🔍", T(S_E_FIND), L"Ctrl+F", 0); menuAdd(m, ID_E_REPL, L"", T(S_E_REPL), L"Ctrl+H", 0); menuAdd(m, ID_E_GOTO, L"", T(S_E_GOTO), L"Ctrl+G", 0);
        menuSep(m);
        menuAdd(m, ID_E_DUP, L"", T(S_E_DUP), L"Ctrl+D", 0); menuAdd(m, ID_E_DELLN, L"", T(S_E_DELLN), L"Ctrl+Shift+K", 0);
        menuAdd(m, ID_E_UP, L"", T(S_E_UP), L"Alt+↑", 0); menuAdd(m, ID_E_DOWN, L"", T(S_E_DOWN), L"Alt+↓", 0);
        menuAdd(m, ID_E_COMMENT, L"", T(S_E_COMMENT), L"Ctrl+/", 0);
        menuAdd(m, ID_E_INDENT, L"", T(S_E_INDENT), L"Tab", 0); menuAdd(m, ID_E_OUTDENT, L"", T(S_E_OUTDENT), L"Shift+Tab", 0);
        if (!ed || !SendMessageW(hEdit, EM_CANUNDO, 0, 0)) EnableMenuItem(m, ID_E_UNDO, MF_GRAYED);
        if (!ed || !SendMessageW(hEdit, EM_CANREDO, 0, 0)) EnableMenuItem(m, ID_E_REDO, MF_GRAYED);
        if (!ed) { const int g[] = {ID_E_CUT, ID_E_PASTE, ID_E_DUP, ID_E_DELLN, ID_E_UP, ID_E_DOWN, ID_E_COMMENT, ID_E_INDENT, ID_E_OUTDENT}; for (int k = 0; k < 9; k++) EnableMenuItem(m, g[k], MF_GRAYED); }
        if (!tx) { const int g[] = {ID_E_FIND, ID_E_REPL, ID_E_GOTO}; for (int k = 0; k < 3; k++) EnableMenuItem(m, g[k], MF_GRAYED); }
    } else {   /* 보기 */
        menuAdd(m, ID_V_ZIN, L"", T(S_V_ZIN), L"Ctrl+=", 0); menuAdd(m, ID_V_ZOUT, L"", T(S_V_ZOUT), L"Ctrl+-", 0); menuAdd(m, ID_V_ZRESET, L"", T(S_V_ZRESET), L"Ctrl+0", 0);
        menuSep(m);
        int th = themeNow(); const int tn[3] = {S_V_THDEF, S_V_THDARK, S_V_THLIGHT};
        for (int t = 0; t < 3; t++) menuAdd(m, ID_V_TH0 + t, L"", T(tn[t]), NULL, th == t);
        for (int k = 0; k < NPTH && k < 16; k++) menuAdd(m, ID_V_TH0 + 3 + k, L"🧩", PTH[k].name, NULL, th == 3 + k);   /* 플러그인 테마 */
        menuSep(m);
        menuAdd(m, ID_V_PROJ, L"", T(S_V_PROJ), L"Alt+1", EXPL && !HIDEP[JDH_PANE_PROJECT]); menuAdd(m, ID_V_LOG, L"", T(S_V_LOG), L"Alt+4", LOGV);
        menuAdd(m, ID_V_FULL, L"", T(S_V_FULL), L"F11", FULLS);
        if (ZOOM == 100) EnableMenuItem(m, ID_V_ZRESET, MF_GRAYED);
    }
#undef MADD
    return m;
}
static int MBSHOT;   /* 시험 (--shots): 열린 메뉴를 찍고 닫음 */
static void CALLBACK mbarShotT(HWND h, UINT m, UINT_PTR id, DWORD t) {
    (void)h; (void)m; (void)t; KillTimer(NULL, id); if (!MBSHOT) return;
    static const wchar_t *nm[3] = {L"mfile", L"medit", L"mview"}; wchar_t p[MAX_PATH + 16];
    _snwprintf(p, MAX_PATH + 16, L"%ls-%ls.bmp", SELFOUT, nm[(MBSHOT - 1) % 3]); p[MAX_PATH + 15] = 0; saveScreenOf(hMain, p); MBSHOT = 0; EndMenu();
}
static void mbarOpen(int i) {
    if (i == MBLASTI && GetTickCount() - MBSHUT < 400) { MBLASTI = -1; return; }   /* 열린 메뉴의 단어를 다시 누름 = 닫기만 */
    HWND keep = GetFocus();
    while (i >= 0 && i < 3) {
        MBCUR = i; MBNEXT = -1; InvalidateRect(hBtn[B_MFILE + i], NULL, FALSE);
        HMENU m = mbarBuild(i); RECT br; GetWindowRect(hBtn[B_MFILE + i], &br);
        MBHOOK = SetWindowsHookExW(WH_MSGFILTER, mbarHook, NULL, GetCurrentThreadId());
        int cmd = (int)TrackPopupMenu(m, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD, br.left, br.bottom + SC(4), 0, hMain, NULL);
        if (MBHOOK) UnhookWindowsHookEx(MBHOOK); MBHOOK = NULL; DestroyMenu(m);
        MBCUR = -1; InvalidateRect(hBtn[B_MFILE + i], NULL, FALSE);
        if (cmd) { MBLASTI = -1; if (keep && IsWindowVisible(keep)) SetFocus(keep); SendMessageW(hMain, WM_COMMAND, cmd, 0); return; }
        if (MBNEXT < 0) { MBSHUT = GetTickCount(); MBLASTI = i; }
        i = MBNEXT;
    }
    if (keep && IsWindowVisible(keep)) SetFocus(keep);
}
static void mbarCmd(int id) {
    HWND f = GetFocus(), tgt = f == hLog ? hLog : hEdit;
    switch (id) {
    case ID_E_UNDO: SendMessageW(hEdit, EM_UNDO, 0, 0); break;
    case ID_E_REDO: SendMessageW(hEdit, EM_REDO, 0, 0); break;
    case ID_E_CUT: if (edWritable()) SendMessageW(hEdit, WM_CUT, 0, 0); break;
    case ID_E_COPY: SendMessageW(tgt, WM_COPY, 0, 0); break;
    case ID_E_PASTE: if (edWritable()) SendMessageW(hEdit, EM_PASTESPECIAL, CF_UNICODETEXT, 0); break;
    case ID_E_SELALL: { CHARRANGE a = {0, -1}; SendMessageW(tgt, EM_EXSETSEL, 0, (LPARAM)&a); if (tgt == hLog) return; break; }
    case ID_E_CLIP: cmdClip(); return;
    case ID_E_FIND: cmdFind(0); return;
    case ID_E_REPL: cmdFind(1); return;
    case ID_E_GOTO: cmdGoto(); return;
    case ID_E_DUP: edDup(); break;
    case ID_E_DELLN: edDelLines(); break;
    case ID_E_UP: edMove(-1); break;
    case ID_E_DOWN: edMove(1); break;
    case ID_E_COMMENT: edComment(); break;
    case ID_E_INDENT: edEachLine(1, NULL); break;
    case ID_E_OUTDENT: edEachLine(2, NULL); break;
    case ID_V_ZIN: zoomSet(ZOOM + 10); return;
    case ID_V_ZOUT: zoomSet(ZOOM - 10); return;
    case ID_V_ZRESET: zoomSet(100); return;
    case ID_V_PROJ: EXPL = !EXPL; if (EXPL) { PANON = -1; BELOWSHOW = 0; } layout(); InvalidateRect(hMain, NULL, FALSE); return;
    case ID_V_LOG: LOGV = !LOGV; layout(); InvalidateRect(hMain, NULL, FALSE); return;
    case ID_V_FULL: fullToggle(); return;
    case ID_F_REOPEN: reopenClosed(); return;
    case ID_F_CLOSETAB: closeDoc(CURD); return;
    case ID_F_RECENT: projMenu(); return;
    case ID_F_EXIT: PostMessageW(hMain, WM_CLOSE, 0, 0); return;
    default: if (id >= ID_V_TH0 && id < ID_V_TH0 + 3 + NPTH) themePick(id - ID_V_TH0); return;
    }
    if (IsWindowVisible(hEdit)) SetFocus(hEdit);
}

static int DRAG; static int DRAGY0, DRAGH0;
static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_FINDMSG && WM_FINDMSG) { onFindMsg((FINDREPLACEW*)lp); return 0; }
    switch (msg) {
    case WM_SIZE: layout(); return 0;
    case WM_ACTIVATE: {   /* 알트탭으로 나갔다 오면 포커스가 창 자체로 가서 편집기 커서 · 선택이 사라진 것처럼 보이고 다음 클릭에 풀림 → 떠날 때 포커스를 기억했다가 돌아오면 그대로 (선택 · 커서 위치 유지) */
        static HWND focSave;
        if (LOWORD(wp) != WA_INACTIVE && !HIWORD(wp)) { static DWORD lastF; DWORD nw = GetTickCount(); if (nw - lastF > 1500) { lastF = nw; plFire(JDH_EV_FOCUS, L""); } }   /* 돌아옴 (1.5초에 한 번까지) */
        if (LOWORD(wp) == WA_INACTIVE) { acClose(); HWND f = GetFocus(); if (f && IsChild(h, f)) focSave = f; }
        else if (!HIWORD(wp) && focSave && IsWindow(focSave) && IsWindowVisible(focSave) && IsChild(h, focSave)) { SetFocus(focSave); return 0; }
        break;
    }
    case WM_APP + 77: devRestart(); return 0;   /* 쓰던 플러그인의 새 판을 놓은 뒤 「예」 = 다시 엶 */
    case WM_DROPFILES: {   /* .jbp = 플러그인 설치 · 그 밖 = 프로젝트로 복사 (탐색기 폴더 위 = 그 폴더 · 0.9.6) */
        HDROP hd = (HDROP)wp; dropFiles(hd, 0, 0); DragFinish(hd); return 0;
    }
    case WM_CLIPBOARDUPDATE: clipGrab(); return 0;   /* 클립보드 기록 */
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC wdc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HDC dc = CreateCompatibleDC(wdc); HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom); HGDIOBJ ob = SelectObject(dc, bm);
        fillRect(dc, 0, 0, r.right, r.bottom, TH.bg); paintMain(dc);
        BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc);
        EndPaint(h, &ps); return 0;
    }
    case WM_CTLCOLORLISTBOX: { HDC dc = (HDC)wp; SetBkColor(dc, TH.panel2); SetTextColor(dc, TH.text); return (LRESULT)brPanel2; }
    case WM_INITMENUPOPUP: if (NUMSUB) UMPEND = (HMENU)wp; break;
    case WM_ENTERIDLE:   /* 플러그인 메뉴: 체크된 줄 (지금 값 · 지금 지점) 을 열리자마자 선택 상태로 · 하위 메뉴도 펼쳐질 때 */
        if (wp == MSGF_MENU && UMSEL >= 0 && lp) { int k = UMSEL; UMSEL = -1; SendMessageW((HWND)lp, 0x01E5 /* MN_SELECTITEM */, (WPARAM)k, 0); }
        if (wp == MSGF_MENU && UMPEND) { HMENU sm = UMPEND; UMPEND = NULL; int k = -1; for (int z = 0; z < NUMSUB; z++) if (UMSUBM[z] == sm) k = UMSUBP[z];
            if (k >= 0) for (HWND w = FindWindowExW(NULL, NULL, L"#32768", NULL); w; w = FindWindowExW(NULL, w, L"#32768", NULL))
                if (IsWindowVisible(w) && (HMENU)SendMessageW(w, 0x01E1 /* MN_GETHMENU */, 0, 0) == sm) { SendMessageW(w, 0x01E5, (WPARAM)k, 0); break; } }
        break;
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *m = (MEASUREITEMSTRUCT *)lp;
        if (m->CtlType == ODT_MENU) { menuMeasure(m); return TRUE; }
        if (m->CtlType == ODT_LISTBOX) { m->itemHeight = SC(26); return TRUE; }
        break;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)lp;
        if (d->CtlType == ODT_MENU) { menuDraw(d); return TRUE; }
        if (d->CtlType == ODT_BUTTON) { drawBtn(d); return TRUE; }
        if (d->CtlType == ODT_LISTBOX && d->itemID != (UINT)-1) {   /* 자동완성 줄: 이름 · 설명 (흐리게) */
            RECT rc = d->rcItem; int sel = (d->itemState & ODS_SELECTED) != 0;
            fillRect(d->hDC, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, sel ? mix(TH.panel2, TH.accent, 60) : TH.panel2);
            if (sel) fillRect(d->hDC, rc.left, rc.top, SC(3), rc.bottom - rc.top, TH.accent);
            wchar_t t[300]; SendMessageW(d->hwndItem, LB_GETTEXT, d->itemID, (LPARAM)t);
            wchar_t *tab = wcschr(t, L'\t'); if (tab) *tab++ = 0;
            {   /* 종류 아이콘 (Lite 와 같음: x 변수 · ƒ 함수 · {} 모듈 · T 형식 · ▤ 키워드 · ◇ 상수 · ⬚ 스니펫) */
                static HFONT fSym; static int fPx; int px = SC(14); if (!fSym || fPx != px) { if (fSym) DeleteObject(fSym); fSym = CreateFontW(-px, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI Symbol"); fPx = px; }
                int ki = (int)d->itemID < nAcShown ? acKind(acAt(acShown[d->itemID])->kind) : 9;
                textAt(d->hDC, fSym, ACK[ki].c, rc.left + SC(6), rc.top, SC(20), rc.bottom - rc.top, ACK[ki].ic, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            int lx = rc.left + SC(30);
            textAt(d->hDC, hFontCode, TH.text, lx, rc.top, rc.right - lx - SC(4), rc.bottom - rc.top, t, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            if (tab) { int lw = textW(d->hDC, hFontCode, t) + SC(18); textAt(d->hDC, hFontSmall, TH.dim, lx + lw, rc.top, rc.right - lx - lw - SC(6), rc.bottom - rc.top, tab, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); }
            return TRUE;
        }
        break;
    }
    case WM_SETCURSOR: { POINT pt; GetCursorPos(&pt); ScreenToClient(h, &pt); RECT r; GetClientRect(h, &r); int py = runTop(r.bottom);
        if ((HWND)wp == h && LOGV && pt.x >= STW && pt.x < r.right - RSTW && pt.y >= py - SC(3) && pt.y < py + SC(4)) { SetCursor(LoadCursor(NULL, IDC_SIZENS)); return TRUE; }
        { int sw = sideW(r.right), ex = r.right - RSTW - sw; if ((HWND)wp == h && sw && !SMAX && pt.y >= TBH && pt.y < py && pt.x >= ex - SC(3) && pt.x < ex + SC(4)) { SetCursor(LoadCursor(NULL, IDC_SIZEWE)); return TRUE; } }   /* 사이드바 폭 */
        break; }
    case WM_LBUTTONDOWN: { RECT r; GetClientRect(h, &r); int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp), py = runTop(r.bottom);
        if (x < STW) {   /* 도구 창 줄: 프로젝트 · 실행 창 보이기 / 숨기기 */
            for (int k = 0; k < 2; k++) { RECT ic = stripeIcon(k, r.bottom); if (y >= ic.top && y < ic.bottom) { if (k == 0) { EXPL = !EXPL; if (EXPL) { PANON = -1; BELOWSHOW = 0; } } else LOGV = !LOGV; layout(); InvalidateRect(h, NULL, FALSE); } }
            for (int k = 0; k < NPLP; k++) { RECT ic = stripeIcon(2 + k, r.bottom); if (y >= ic.top && y < ic.bottom) { PANON = PANON == k ? -1 : k; if (PANON >= 0) { EXPL = 0; BELOWSHOW = 0; } layout(); InvalidateRect(h, NULL, FALSE); } }
            if (belowVis()) { RECT ic = stripeIcon(2 + NPLP, r.bottom); if (y >= ic.top && y < ic.bottom) { BELOWSHOW = !BELOWSHOW; if (BELOWSHOW) { EXPL = 0; PANON = -1; } else EXPL = 1; layout(); InvalidateRect(h, NULL, FALSE); } }   /* 폴더 아래 창 */
            return 0;
        }
        if (RSTW && x >= r.right - RSTW) {   /* 오른쪽 도구 창 줄: 사이드바 펼치기 / 접기 */
            for (int k = 0; k < NPLS; k++) { RECT ic = sideIcon(k, r.right); if (y >= ic.top && y < ic.bottom) { SIDEON = SIDEON == k ? -1 : k; layout(); viewSync(); InvalidateRect(h, NULL, FALSE); cfgSave(); } }
            return 0;
        }
        { int sw = sideW(r.right), ex = r.right - RSTW - sw;
          if (sw) { RECT f = sideFold(r.right); if (x >= f.left && x < f.right && y >= f.top && y < f.bottom) { SIDEON = -1; SIDEMAX = 0; layout(); viewSync(); InvalidateRect(h, NULL, FALSE); cfgSave(); return 0; }
                    RECT m = sideMaxR(r.right); if (x >= m.left && x < m.right && y >= m.top && y < m.bottom) { SIDEMAX = !SIDEMAX; layout(); viewSync(); InvalidateRect(h, NULL, TRUE); return 0; }
                    if (!SMAX && y >= TBH && y < py && x >= ex - SC(3) && x < ex + SC(4)) { DRAG = 2; DRAGY0 = x; DRAGH0 = SIDEW; SetCapture(h); return 0; } } }
        if (LOGV && x >= STW && y >= py - SC(3) && y < py + SC(4)) { DRAG = 1; DRAGY0 = y; DRAGH0 = LOGH; SetCapture(h); } return 0; }
    case WM_MOUSEMOVE: if (DRAG == 1) { LOGH = DRAGH0 + MulDiv(DRAGY0 - GET_Y_LPARAM(lp), 96, DPI); if (LOGH < 60) LOGH = 60; layout(); }
        else if (DRAG == 2) { SIDEW = DRAGH0 + MulDiv(DRAGY0 - GET_X_LPARAM(lp), 96, DPI); if (SIDEW < 220) SIDEW = 220; if (SIDEW > 1200) SIDEW = 1200; layout(); } return 0;
    case WM_LBUTTONUP: if (DRAG) { if (DRAG == 2) cfgSave(); DRAG = 0; ReleaseCapture(); } return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id >= ID_PL_FIRST && id < ID_PL_FIRST + NPLC) { PLC[id - ID_PL_FIRST].fn(PLC[id - ID_PL_FIRST].ud); return 0; }
        if (id >= ID_PLB_FIRST && id < ID_PLB_FIRST + NPLB) { PLB[id - ID_PLB_FIRST].fn(PLB[id - ID_PLB_FIRST].ud); return 0; }   /* 플러그인 도구 막대 단추 (API 2) */
        if (id >= ID_BTN && id < ID_BTN + B_N) {
            switch (id - ID_BTN) {
            case B_SHELL: cmdShell(); break;
            case B_DEBUG: cmdDebug(); break;
            case B_DCONT: dbgGo("run"); break; case B_DOVER: dbgGo("over"); break; case B_DINTO: dbgGo("into"); break; case B_DOUT: dbgGo("out"); break;
            case B_RUN: cmdRun(); break; case B_STOP: cmdStop(); break; case B_CHECK: runJdhCmd(L"check", L"jdh check"); break;
            case B_MENU: mainMenu(); break;
            case B_MFILE: mbarOpen(0); return 0; case B_MEDIT: mbarOpen(1); return 0; case B_MVIEW: mbarOpen(2); return 0; case B_MSET: cmdSettings(); break;
            case B_ADDFILE: selDir(); cmdNewFile(0); break; case B_ADDDIR: selDir(); cmdNewFile(1); break;   /* 선택된 폴더 안에 (웹 판처럼) */
            case B_RENAMEB: if (selPath()) cmdRename(); else status(L"%ls", T(S_PICKFIRST)); break;
            case B_DELB: if (selPath()) cmdDelete(); else status(L"%ls", T(S_PICKFIRST)); break;
            case B_MOREB: moreMenu(); break;
            case B_CLEAR: SetWindowTextW(hLog, L""); LOGBOL = 1; for (int i = 0; i < NLK; i++) free(LKS[i].url); NLK = 0; break;
            case B_PROJ: projMenu(); break;
            case B_SET: cmdSettings(); break;
            case B_HIDE: LOGV = 0; layout(); break;
            case B_WNEW: newProjMenu(); break;
            case B_WOPEN: cmdOpen(); break;
            }
            SetFocus(hEdit); return 0;
        }
        if (id >= ID_R_FIRST && id < ID_R_FIRST + 12) { recentLoad(); int k = id - ID_R_FIRST; if (k < NRECENT) { wchar_t d[MAX_PATH]; wcscpy(d, RECENT[k]); if (!PROJ[0] || _wcsicmp(d, PROJ)) openProject(d); } return 0; }
        if (id >= ID_E_UNDO && id <= ID_MB_LAST) { mbarCmd(id); return 0; }   /* 메뉴 막대 (편집 · 보기 · 파일 추가 항목) */
        switch (id) {
        case ID_C_NEWFILE: if (!PROJ[0]) return 0; MENUPATH[0] = 0; cmdNewFile(0); edFocus(); return 0;
        case ID_C_NEWP: newProjMenu(); return 0;
        case ID_C_OPEN: cmdOpen(); return 0;
        case ID_C_SAVE: saveUser(-1); return 0;
        case ID_C_CHECK: runJdhCmd(L"check", L"jdh check"); return 0;
        case ID_C_HTML: cmdHtml(); return 0;
        case ID_C_EXE: {   /* 빌드 전에: 디버그 창 (콘솔 · print · 오류) 을 같이 띄우는 EXE 로 만들지 묻기 — 서버 프로젝트는 늘 콘솔이라 묻지 않음 */
            wchar_t sb[MAX_PATH]; int srvP = 0; if (PROJ[0]) { _snwprintf(sb, MAX_PATH, L"%ls\\server.bat", PROJ); sb[MAX_PATH - 1] = 0; srvP = fileExists(sb); }
            int a = SELFTEST || srvP || !PROJ[0] ? IDNO : MessageBoxW(hMain, T(S_EXE_CON), L"JawBreaker Dev.", MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2);
            if (a == IDCANCEL) return 0;
            runJdhCmd(a == IDYES ? L"build exe --console" : L"build exe", L"jdh build exe"); return 0; }
        case ID_C_APK: cmdApk(); return 0;
        case ID_C_CONSOLE: consoleMenu(); return 0;
        case ID_C_CNDECK: runJdhCmd(L"build deck", L"jdh build deck"); return 0;
        case ID_C_CNNRO: if (SELFTEST || MessageBoxW(hMain, T(S_CN_ASK), L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONWARNING) == IDOK) runJdhCmd(L"build switch", L"jdh build switch"); return 0;
        case ID_C_CNPSW: runJdhCmd(L"build port --console switch", L"jdh build port"); return 0;
        case ID_C_CNPXB: runJdhCmd(L"build port --console xbox", L"jdh build port"); return 0;
        case ID_C_CNPPS: runJdhCmd(L"build port --console ps", L"jdh build port"); return 0;
        case ID_C_NEWPROG: cmdNewProject(0); return 0;
        case ID_C_SRVJB: cmdNewProject(1); return 0;
        case ID_C_SRVNODE: cmdNewProject(2); return 0;
        case ID_C_SRVPY: cmdNewProject(3); return 0;
        case ID_C_SRVPHP: cmdNewProject(4); return 0;
        case ID_C_RUNASK: CFG.askRun = !CFG.askRun; cfgSave(); return 0;
        case ID_C_SETTINGS: cmdSettings(); return 0;
        case ID_C_PICON: cmdProjIcon(PROJ); return 0;
        case ID_C_PORT: cmdPort(); return 0;
        case ID_C_CLOSEP: closeProject(); return 0;
        case ID_M_IMPORT: cmdImport(); return 0;
        case ID_M_ZIP: cmdZip(); return 0;
        case ID_C_EXPLORE: MENUPATH[0] = 0; /* 프로젝트 폴더 · 아래 ID_M_EXPLORE 로 이어짐 */
        case ID_M_EXPLORE: { wchar_t d[MAX_PATH]; menuDir(d); ShellExecuteW(hMain, L"explore", d, NULL, NULL, SW_SHOWNORMAL); return 0; }
        case ID_M_NEWFILE: cmdNewFile(0); edFocus(); return 0;
        case ID_M_NEWDIR: cmdNewFile(1); edFocus(); return 0;
        case ID_M_RENAME: cmdRename(); edFocus(); return 0;
        case ID_M_DELETE: cmdDelete(); edFocus(); return 0;
        case ID_EDIT:
            if (HIWORD(wp) == EN_CHANGE && !COLORING && CURD >= 0) { DOCS[CURD].ver++; lkEdit();   /* 빨간 줄 검사는 저장할 때만 (전에는 0.7 초 쉬면) */ if (!DOCS[CURD].dirty) { DOCS[CURD].dirty = 1; tabLabel(CURD); } SetTimer(h, TIMER_COLOR, 80, NULL); InvalidateRect(hGut, NULL, FALSE); InvalidateRect(hTabs, NULL, FALSE); }
            if (HIWORD(wp) == EN_VSCROLL || HIWORD(wp) == EN_UPDATE) InvalidateRect(hGut, NULL, FALSE);
            return 0;
        case ID_AC: if (HIWORD(wp) == LBN_DBLCLK) acAccept(); else if (HIWORD(wp) == LBN_SELCHANGE) { int k = (int)SendMessageW(hAc, LB_GETCURSEL, 0, 0); if (k >= 0 && k < nAcShown) { AcItem *a = acAt(acShown[k]); status(L"%ls %ls — %ls", a->label, a->detail, a->doc); } } return 0;
        }
        break;
    }
    case WM_TIMER:
        if (wp == TIMER_COLOR) { KillTimer(h, TIMER_COLOR); if (COMPOSING) SetTimer(h, TIMER_COLOR, 150, NULL); else { colorVisible(); if (CURD >= 0 && lgBlock(langOf(DOCS[CURD].path))) { BGLINE = (int)SendMessageW(hEdit, EM_GETFIRSTVISIBLELINE, 0, 0); SetTimer(h, TIMER_BGCOLOR, 15, NULL); } } }   /* 여러 줄 주석이 있는 언어: 아래 줄도 다시 (뒤에서) */
        else if (wp == TIMER_BGCOLOR) colorBackground();
        else if (wp == TIMER_AUTOSAVE) autosaveNow();
        else if (wp == TIMER_DIRSYNC) dirsyncTick();
        else if (wp == TIMER_LINT) { if (COMPOSING) SetTimer(h, TIMER_LINT, 300, NULL); else { KillTimer(h, TIMER_LINT); lintStart(CURD); } }
        return 0;
    case MM_MCINOTIFY: ambNotify(wp, lp); return 0;
    case WM_NOTIFY: {
        NMHDR *nh = (NMHDR*)lp;
        if (nh->idFrom == ID_LOG && nh->code == EN_LINK) {   /* 로그의 링크 [[…]] → 브라우저 */
            ENLINK *el = (ENLINK *)lp;
            if (el->msg == WM_LBUTTONUP) for (int i = NLK - 1; i >= 0; i--) if (el->chrg.cpMin >= LKS[i].a && el->chrg.cpMin < LKS[i].b) { ShellExecuteW(hMain, L"open", LKS[i].url, NULL, NULL, SW_SHOWNORMAL); return 1; }
            return 0;
        }
        if (nh->idFrom == ID_EDIT && nh->code == EN_DROPFILES) { ENDROPFILES *df = (ENDROPFILES *)lp; dropFiles((HDROP)df->hDrop, 1, df->cp); return 0; }   /* 코드 칸에 놓은 파일 = 경로 (RichEdit 가 넣지 않게 0) */
        if (nh->idFrom == ID_EDIT && nh->code == EN_SELCHANGE) { InvalidateRect(hPath, NULL, FALSE); InvalidateRect(hGut, NULL, FALSE); return 0; }
        if (nh->idFrom == ID_TREE && nh->code == TVN_SELCHANGEDW) {
            return 0;   /* 줄이 골라지는 것만으로는 열지 않음 — 글자로 이름 찾기 · 목록 다시 만들기에 옆 파일 (run.bat 등) 이 열리지 않게 · 열기 = 누르기 · Enter (treeSub) */
        } else if (nh->idFrom == ID_TREE && nh->code == NM_RCLICK) { treeMenu(); return 1; }
        else if (nh->idFrom == ID_TREE && nh->code == NM_CUSTOMDRAW) {   /* 줄을 직접 그림 (ㄴ · ▸ · 폴더 · 파일 아이콘) */
            NMTVCUSTOMDRAW *cd = (NMTVCUSTOMDRAW *)lp;
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) return treeDraw(cd);
            return CDRF_DODEFAULT;
        }
        return 0;
    }
    case WM_APP_OUT: {
        wchar_t *w = (wchar_t*)lp; if (DBGON) dbgOut(w); else logAppend(w);
        for (wchar_t *q = w; (q = wcsstr(q, L"✖")); q++) { wchar_t full[MAX_PATH]; int ln; if (parseErr(q, full, &ln) && !ERRLINE) {   /* 첫 오류 줄 = 본문 바탕 + 줄 번호 칸을 빨갛게 (문법 검사 오류와 같게) */
            wcscpy(ERRPATH, full); ERRLINE = ln; ERRVER = -1; for (int k = 0; k < NDOCS; k++) if (!_wcsicmp(DOCS[k].path, full)) ERRVER = DOCS[k].ver;
            wchar_t *m = q; while (*m && *m != L'\r' && *m != L'\n' && !(m[0] == L' ' && m[1] == L' ')) m++; while (*m == L' ') m++;
            int n = 0; while (n < 159 && m[n] && m[n] != L'\r' && m[n] != L'\n') { ERRMSG[n] = m[n]; n++; } ERRMSG[n] = 0;
            if (errIn(CURD)) { lintMark(); status(T(S_LINT_ERR), baseName(ERRPATH), ERRLINE, ERRMSG); }
            if (hGut) InvalidateRect(hGut, NULL, FALSE);
        } }
        free(w); return 0;
    }
    case WM_APP_LINT: lintDone((LintRes *)lp); return 0;
    case WM_APP_END: {
        RUNTAB[0] = 0;
        logLine(T(S_DONE), (unsigned long)wp, (GetTickCount() - childStart) / 1000.0);
        { wchar_t ec[16]; _snwprintf(ec, 16, L"%lu", (unsigned long)wp); ec[15] = 0; plFire(JDH_EV_RUNEND, ec); }
        if (childJob) { CloseHandle(childJob); childJob = NULL; }
        if (childProc) { CloseHandle(childProc); childProc = NULL; }
        if (hChildIn) { CloseHandle(hChildIn); hChildIn = NULL; }
        if (DBGON) { DBGON = 0; DBGPAUSE = 0; DBGLINE = 0; free(DBGCARRY); DBGCARRY = NULL; dbgButtons(); if (hGut) InvalidateRect(hGut, NULL, FALSE); }
        enableButtons(); treeReload();
        if (SELFTEST && !EMUSHOT) selftestNext();
        return 0;
    }
    case WM_CLOSE: if (!askSaveAll()) return 0; cmdStop(); DestroyWindow(h); return 0;
    case WM_DESTROY: mediaClose(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static HWND mkChild(const wchar_t *cls, WNDPROC proc, int id, HINSTANCE hi) {
    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = proc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = cls; RegisterClassExW(&wc);
    return CreateWindowExW(0, cls, L"", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hMain, (HMENU)(INT_PTR)id, hi, NULL);
}
static HFONT mkFont(int px, int weight, const wchar_t *face) { return CreateFontW(-SC(px), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face); }
static void uiBase(void) {   /* 화면 배율 · 테마 · 글꼴 (한 번) — 주 창보다 먼저 뜨는 업데이트 창도 씀 */
    static int once; if (once) return; once = 1;
    { HDC dc = GetDC(NULL); DPI = GetDeviceCaps(dc, LOGPIXELSY); ReleaseDC(NULL, dc); if (DPI < 96) DPI = 96; }
    themeSet(themeNow());
    /* 글꼴: 화면 글자 = Segoe UI (한글은 맑은 고딕으로 이어짐) · 코드 = Consolas (웹 판 --fs 14px · 줄 22px) */
    hFontUI = mkFont(13, FW_NORMAL, L"Segoe UI"); hFontBold = mkFont(13, FW_SEMIBOLD, L"Segoe UI"); hFontBrand = mkFont(17, FW_BOLD, L"Segoe UI");
    hFontSmall = mkFont(11, FW_NORMAL, L"Segoe UI"); hFontEmoji = mkFont(15, FW_NORMAL, L"Segoe UI Emoji");
    hFontCode = mkFont(14 * ZOOM / 100, FW_NORMAL, CODEFACE); hFontLog = mkFont(13, FW_NORMAL, CODEFACE); hFontPath = mkFont(13, FW_NORMAL, L"Segoe UI");
    hFontIcon = mkFont(15, FW_NORMAL, L"Segoe UI Symbol"); hFontTitle = mkFont(15, FW_SEMIBOLD, L"Segoe UI");
}
static void createUI(HINSTANCE hi) {
    LoadLibraryW(L"Msftedit.dll");
    uiBase();
    INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_TREEVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES}; InitCommonControlsEx(&ic);
    WM_FINDMSG = RegisterWindowMessageW(FINDMSGSTRINGW);
    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = WndProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL; wc.lpszClassName = L"JawBreakerDev"; wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    RegisterClassExW(&wc);
    hMain = CreateWindowExW(0, L"JawBreakerDev", L"JawBreaker Dev.", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, SC(1280), SC(820), NULL, NULL, hi, NULL);
    DragAcceptFiles(hMain, TRUE);   /* .jbp 끌어다 놓기 = 플러그인 설치 · 다른 파일 = 프로젝트로 복사 */
    AddClipboardFormatListener(hMain);   /* 편집 → 클립보드 기록 */
    darkTitle(hMain);
    { WNDCLASSEXW wc2; ZeroMemory(&wc2, sizeof wc2); wc2.cbSize = sizeof wc2; wc2.lpfnWndProc = WelProc; wc2.hInstance = hi; wc2.hCursor = LoadCursor(NULL, IDC_ARROW); wc2.lpszClassName = L"JBDevWelcome"; RegisterClassExW(&wc2);
      hWel = CreateWindowExW(0, L"JBDevWelcome", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, hMain, NULL, hi, NULL); }
    for (int i = 0; i < B_N; i++) {
        int st = i == B_PROJ ? BS_J_WIDGET : (i == B_WNEW || i == B_WOPEN) ? (BS_J_PLAIN | BS_J_ONBG) : (i == B_SHELL || (i >= B_DCONT && i <= B_DOUT)) ? BS_J_PLAIN : (i >= B_MFILE && i <= B_MSET) ? BS_J_MBAR : BS_J_ICON;
        hBtn[i] = mkBtn(i == B_WNEW || i == B_WOPEN ? hWel : hMain, ID_BTN + i, L"", st);
    }
    btnTexts();
    hTree = CreateWindowExW(0, WC_TREEVIEWW, L"", WS_CHILD | WS_VISIBLE | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_FULLROWSELECT | TVS_TRACKSELECT, 0, 0, 10, 10, hMain, (HMENU)ID_TREE, hi, NULL);
    SendMessageW(hTree, WM_SETFONT, (WPARAM)hFontUI, TRUE); SendMessageW(hTree, TVM_SETITEMHEIGHT, SC(26), 0); SendMessageW(hTree, TVM_SETINDENT, SC(16), 0); darkScroll(hTree); SetWindowSubclass(hTree, treeSub, 2, 0);
    hTabs = mkChild(L"JBDevTabs", TabsProc, ID_TAB, hi);
    hPath = mkChild(L"JBDevPath", PathProc, ID_PATH, hi);
    hGut = mkChild(L"JBDevGutter", GutProc, ID_GUT, hi);
    hView = mkChild(L"JBDevView", ViewProc, 4321, hi); ShowWindow(hView, SW_HIDE);
    hEdit = CreateWindowExW(0, MSFTEDIT_CLASS, L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_NOHIDESEL | ES_WANTRETURN, 0, 0, 10, 10, hMain, (HMENU)ID_EDIT, hi, NULL);
    SendMessageW(hEdit, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);   /* 색칠하려면 서식 있는 글 (붙여 넣기는 글자만) */
    SendMessageW(hEdit, WM_SETFONT, (WPARAM)hFontCode, TRUE); SendMessageW(hEdit, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SCROLL | ENM_UPDATE | ENM_SELCHANGE | ENM_DROPFILES); SendMessageW(hEdit, EM_EXLIMITTEXT, 0, 64 * 1024 * 1024);
    { PARAFORMAT2 pf; ZeroMemory(&pf, sizeof pf); pf.cbSize = sizeof pf; pf.dwMask = PFM_TABSTOPS | PFM_LINESPACING; pf.cTabCount = 32; for (int i = 0; i < 32; i++) pf.rgxTabs[i] = (i + 1) * 4 * 120; pf.bLineSpacingRule = 4; pf.dyLineSpacing = 330 * ZOOM / 100; SendMessageW(hEdit, EM_SETPARAFORMAT, 0, (LPARAM)&pf); }
    SendMessageW(hEdit, EM_SETREADONLY, TRUE, 0); darkScroll(hEdit); tomInit();
    hLog = CreateWindowExW(0, MSFTEDIT_CLASS, L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY, 0, 0, 10, 10, hMain, (HMENU)ID_LOG, hi, NULL);
    SendMessageW(hLog, WM_SETFONT, (WPARAM)hFontLog, TRUE); SendMessageW(hLog, EM_EXLIMITTEXT, 0, 16 * 1024 * 1024); SendMessageW(hLog, EM_SETEVENTMASK, 0, ENM_LINK); darkScroll(hLog);
    hAc = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"LISTBOX", L"", WS_POPUP | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS, 0, 0, 10, 10, hMain, NULL, hi, NULL);
    SetWindowLongPtrW(hAc, GWLP_ID, ID_AC); SendMessageW(hAc, WM_SETFONT, (WPARAM)hFontCode, TRUE); darkScroll(hAc);
    editColors();
    enableButtons(); layout(); setTitle(); status(L"%ls", T(S_NOPROJ));
}
/* 설명서 · 자동완성 목록이 있는 곳: 설치본 = bin\..\editor\native · 개발 중 = 저장소의 editor\native */
static void findNatDir(void) {
    const wchar_t *cand[] = {L"%ls\\..\\editor\\native", L"%ls\\editor\\native", L"%ls\\..\\..\\editor\\native", NULL};
    for (int i = 0; cand[i]; i++) { wchar_t p[MAX_PATH], f[MAX_PATH]; _snwprintf(p, MAX_PATH, cand[i], BINDIR); p[MAX_PATH - 1] = 0; if (dirExists(p) && GetFullPathNameW(p, MAX_PATH, f, NULL)) { wcscpy(NATDIR, f); return; } }
    NATDIR[0] = 0;
}

/* 휠 스크롤: RichEdit 의 부드러운 스크롤 (관성처럼 미끄러짐) 을 쓰지 않고 그 자리에서 줄 단위로 바로 옮김
 *   delta > 0 = 위 (세로) · 왼쪽 (Shift+휠) · hw = 가로 휠 (delta > 0 = 오른쪽) */
static void wheelScroll(HWND h, int horiz, int delta, int hw) {
    static int acc[2][2]; int *a = &acc[h == hLog][horiz ? 1 : 0];
    if ((*a > 0 && delta < 0) || (*a < 0 && delta > 0)) *a = 0;   /* 방향이 바뀌면 남은 양은 버림 */
    *a += delta;
    UINT per = 3; SystemParametersInfoW(horiz ? SPI_GETWHEELSCROLLCHARS : SPI_GETWHEELSCROLLLINES, 0, &per, 0);
    if (per == WHEEL_PAGESCROLL || per > 100) per = 20;
    if (!per) return;
    int n = *a * (int)per / WHEEL_DELTA; if (!n) return;   /* 터치패드의 작은 delta 는 모아서 */
    *a -= n * WHEEL_DELTA / (int)per;
    if (horiz) SendMessageW(h, EM_LINESCROLL, (WPARAM)(hw ? n : -n), 0);
    else SendMessageW(h, EM_LINESCROLL, 0, (LPARAM)-n);
    if (h == hEdit && hGut) InvalidateRect(hGut, NULL, FALSE);
}
/* 자동 들여쓰기 (웹 판과 같음): Enter = 윗줄의 들여쓰기를 따라감 · '{' 로 끝나면 빈칸 4개 더 · '{|}' 사이면 세 줄로 벌리고 가운데에 커서
 *   줄 첫머리 (앞이 빈칸뿐) 에서 '}' 를 치면 빈칸 4개 (또는 탭 하나) 를 지움 · 모두 되돌리기 (Ctrl+Z) 로 한 번에 되돌림 */
static wchar_t *lineBefore(int *ls, int *pos) {   /* 커서가 있는 줄의 처음부터 커서까지 */
    CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr); if (cr.cpMin != cr.cpMax) return NULL;
    int ln = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax); *ls = (int)SendMessageW(hEdit, EM_LINEINDEX, ln, 0); *pos = cr.cpMax;
    int n = *pos - *ls; if (n < 0 || n > 4000) return NULL;
    wchar_t *t = malloc((n + 1) * sizeof(wchar_t)); TEXTRANGEW tr = {{*ls, *pos}, t}; int got = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr); t[got > 0 ? got : 0] = 0; return t;
}
static int autoIndentEnter(void) {
    if (CURD < 0 || DOCS[CURD].ro || DOCS[CURD].kind) return 0;
    int ls, pos; wchar_t *t = lineBefore(&ls, &pos); if (!t) return 0;
    int ni = 0; while (t[ni] == L' ' || t[ni] == L'\t') ni++;
    int e = (int)wcslen(t); while (e > 0 && (t[e - 1] == L' ' || t[e - 1] == L'\t')) e--;
    int open = e > 0 && t[e - 1] == L'{';
    wchar_t after[64] = L""; { TEXTRANGEW tr = {{pos, pos + 63}, after}; int g = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr); after[g > 0 ? g : 0] = 0; }
    int sp = 0; while (after[sp] == L' ' || after[sp] == L'\t') sp++;
    int closeNext = open && after[sp] == L'}';
    wchar_t *ins = malloc((2 * ni + 16) * sizeof(wchar_t)); int o = 0;
    ins[o++] = L'\r'; for (int i = 0; i < ni; i++) ins[o++] = t[i]; if (open) for (int i = 0; i < 4; i++) ins[o++] = L' ';
    int caret = o;
    if (closeNext) { ins[o++] = L'\r'; for (int i = 0; i < ni; i++) ins[o++] = t[i]; }
    ins[o] = 0;
    if (closeNext && sp) { CHARRANGE r = {pos, pos + sp}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&r); }   /* '}' 앞 빈칸은 지우고 다시 맞춤 */
    SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)ins);
    if (closeNext) { CHARRANGE c = {pos + caret, pos + caret}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c); }
    SendMessageW(hEdit, EM_SCROLLCARET, 0, 0);
    free(ins); free(t); return 1;
}
static int autoDedent(void) {
    if (CURD < 0 || DOCS[CURD].ro || DOCS[CURD].kind) return 0;
    int ls, pos; wchar_t *t = lineBefore(&ls, &pos); if (!t) return 0;
    int n = (int)wcslen(t), ok = n > 0; for (int i = 0; i < n; i++) if (t[i] != L' ' && t[i] != L'\t') ok = 0;
    int cut = 0; if (ok) { if (t[n - 1] == L'\t') cut = 1; else while (cut < 4 && cut < n && t[n - 1 - cut] == L' ') cut++; }
    free(t); if (!ok || !cut) return 0;
    CHARRANGE r = {pos - cut, pos}; SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&r); SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"}");
    acClose(); return 1;
}
/* 메시지 하나 처리 (메인 루프 · 시험의 키 입력이 같은 길을 탐) */
static void handleMsg(MSG *m) {
    if (hFind && IsDialogMessageW(hFind, m)) return;
    if (plKeyHook(m)) return;  /* 플러그인 키 훅 (API 2) */
    if (plKeyMsg(m)) return;   /* 플러그인 단축키 */
    if (cvKeyFirst(m)) return;  /* OS 공통 창이 Ctrl · Alt 조합을 먹음 (JDH_EAT) */
    if (m->message == WM_KEYDOWN) {
        int ctrl = GetKeyState(VK_CONTROL) < 0;
        if (acOpen() && m->hwnd == hEdit) {
            int k = (int)SendMessageW(hAc, LB_GETCURSEL, 0, 0);
            if (m->wParam == VK_DOWN) { SendMessageW(hAc, LB_SETCURSEL, k + 1 < nAcShown ? k + 1 : k, 0); SendMessageW(hMain, WM_COMMAND, MAKEWPARAM(ID_AC, LBN_SELCHANGE), 0); return; }
            if (m->wParam == VK_UP) { SendMessageW(hAc, LB_SETCURSEL, k > 0 ? k - 1 : 0, 0); SendMessageW(hMain, WM_COMMAND, MAKEWPARAM(ID_AC, LBN_SELCHANGE), 0); return; }
            if (m->wParam == VK_RETURN || m->wParam == VK_TAB) { acAccept(); return; }
            if (m->wParam == VK_ESCAPE) { acClose(); return; }
            if (m->wParam == VK_LEFT || m->wParam == VK_RIGHT || m->wParam == VK_HOME || m->wParam == VK_END || m->wParam == VK_PRIOR || m->wParam == VK_NEXT) acClose();   /* 자리를 옮기면 닫음 */
        }
        if (m->wParam == VK_F5) { cmdRun(); return; }
        if (DBGPAUSE && m->wParam == VK_F8) { dbgGo("run"); return; }
        if (DBGPAUSE && m->wParam == VK_F10) { dbgGo("over"); return; }
        if (DBGPAUSE && m->wParam == VK_F11) { dbgGo(GetKeyState(VK_SHIFT) < 0 ? "out" : "into"); return; }
        if (m->wParam == VK_F7) { runJdhCmd(L"check", L"jdh check"); return; }
        if (m->wParam == VK_F11 && !DBGPAUSE) { fullToggle(); return; }   /* 보기 → 전체 화면 */
        {   /* 메뉴 막대의 단축키 */
            int sh = GetKeyState(VK_SHIFT) < 0, ed = m->hwnd == hEdit;
            if (ctrl && !sh && m->wParam == 'N') { if (PROJ[0]) { MENUPATH[0] = 0; cmdNewFile(0); edFocus(); } return; }
            if (ctrl && sh && m->wParam == 'N') { newProjMenu(); return; }
            if (ctrl && sh && m->wParam == 'T') { reopenClosed(); return; }
            if (ctrl && sh && m->wParam == 'V') { cmdClip(); return; }
            if (ctrl && !sh && m->wParam == 'G') { cmdGoto(); return; }
            if (ctrl && (m->wParam == VK_OEM_PLUS || m->wParam == VK_ADD)) { zoomSet(ZOOM + 10); return; }
            if (ctrl && (m->wParam == VK_OEM_MINUS || m->wParam == VK_SUBTRACT)) { zoomSet(ZOOM - 10); return; }
            if (ctrl && (m->wParam == '0' || m->wParam == VK_NUMPAD0)) { zoomSet(100); return; }
            if (ed && ctrl && !sh && m->wParam == 'D') { edDup(); return; }
            if (ed && ctrl && sh && m->wParam == 'K') { edDelLines(); return; }
            if (ed && ctrl && (m->wParam == VK_OEM_2 || m->wParam == VK_DIVIDE)) { edComment(); return; }
            if (ed && !ctrl && m->wParam == VK_TAB) {   /* Shift+Tab = 내어쓰기 · 여러 줄을 고른 Tab = 들여쓰기 */
                if (sh) { edEachLine(2, NULL); return; }
                CHARRANGE cr; SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr); if (cr.cpMax > cr.cpMin && edLine(cr.cpMin) != edLine(cr.cpMax)) { edEachLine(1, NULL); return; }
            }
        }
        if (ctrl && m->wParam == 'S') { saveUser(-1); return; }
        if (ctrl && m->wParam == 'O') { cmdOpen(); return; }
        if (ctrl && m->wParam == 'F') { cmdFind(0); return; }
        if (ctrl && m->wParam == 'H') { cmdFind(1); return; }
        if (ctrl && m->wParam == 'W') { closeDoc(CURD); return; }
        if (ctrl && m->wParam == VK_SPACE && m->hwnd == hEdit) { acManual(); return; }
        if (m->wParam == VK_F3 && frWhat[0]) { findNext(GetKeyState(VK_SHIFT) < 0 ? 0 : FR_DOWN); return; }
        if (ctrl && m->wParam == VK_TAB && NDOCS > 1) { int nx = (CURD + (GetKeyState(VK_SHIFT) < 0 ? NDOCS - 1 : 1)) % NDOCS; docStash(); docShow(nx); return; }
        if (m->wParam == VK_TAB && m->hwnd == hEdit && !ctrl) { SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"    "); return; }   /* 탭 = 빈칸 4개 */
        if (m->wParam == VK_RETURN && m->hwnd == hEdit && !ctrl && GetKeyState(VK_SHIFT) >= 0 && autoIndentEnter()) return;   /* 자동 들여쓰기 */
    }
    if (m->message == WM_SYSKEYDOWN && !(m->lParam & (1 << 30))) {   /* Alt+F · E · V = 메뉴 · Alt+↑↓ = 줄 옮기기 · Alt+1 · 4 = 프로젝트 창 · 로그 */
        WPARAM k = m->wParam;
        if (k == 'F' || k == 'E' || k == 'V') { if (!HIDEP[JDH_PANE_TOOLBAR] && IsWindowVisible(hBtn[B_MFILE])) mbarOpen(k == 'F' ? 0 : k == 'E' ? 1 : 2); return; }
        if (k == 'S') { if (CURD >= 0) saveUser(CURD); return; }   /* 지금 파일만 저장 (Ctrl+S = 모두) */
        if (k == '1') { mbarCmd(ID_V_PROJ); return; }
        if (k == '4') { mbarCmd(ID_V_LOG); return; }
    }
    if (m->message == WM_SYSKEYDOWN && m->hwnd == hEdit && (m->wParam == VK_UP || m->wParam == VK_DOWN)) { edMove(m->wParam == VK_UP ? -1 : 1); return; }
    if (m->message == WM_SYSCHAR && m->hwnd == hEdit) return;   /* Alt+글자의 삑 소리 없음 */
    if (m->message == WM_MOUSEWHEEL && m->hwnd == hEdit && (GET_KEYSTATE_WPARAM(m->wParam) & MK_CONTROL)) { zoomSet(ZOOM + (GET_WHEEL_DELTA_WPARAM(m->wParam) > 0 ? 10 : -10)); return; }   /* Ctrl+휠 = 글자 크기 (RichEdit 자체 확대 대신) */
    if (m->message == WM_KEYDOWN && m->hwnd == hEdit && m->wParam == VK_INSERT && GetKeyState(VK_SHIFT) >= 0 && GetKeyState(VK_CONTROL) >= 0) return;   /* Insert = 덮어쓰기 모드 켜기 — 쓰지 않음 (중간에 친 글자가 뒤 글자를 지우던 것) */
    if (m->message == WM_CHAR && m->hwnd == hEdit && TDOC) {   /* 어떤 길로든 덮어쓰기 모드가 켜져 있으면 끔 (끼워 넣기만) */
        ITextSelection *ts = NULL; if (TDOC->lpVtbl->GetSelection(TDOC, &ts) == S_OK && ts) { long fl = 0; if (ts->lpVtbl->GetFlags(ts, &fl) == S_OK && (fl & tomSelOvertype)) ts->lpVtbl->SetFlags(ts, fl & ~tomSelOvertype); ts->lpVtbl->Release(ts); } }
    if (m->message == WM_CHAR && m->hwnd == hEdit && m->wParam == L' ' && GetKeyState(VK_CONTROL) < 0) return;
    if (m->message == WM_CHAR && m->hwnd == hEdit && m->wParam == L'}' && autoDedent()) return;   /* 줄 첫머리의 '}' 는 한 단계 내어씀 */   /* Ctrl+Space 의 빈칸은 넣지 않음 */
    if (m->message == WM_KEYDOWN && m->hwnd == hEdit && ((GetKeyState(VK_CONTROL) < 0 && m->wParam == 'V') || (GetKeyState(VK_SHIFT) < 0 && m->wParam == VK_INSERT))) { SendMessageW(hEdit, EM_PASTESPECIAL, CF_UNICODETEXT, 0); return; }   /* 붙여 넣기는 글자만 */
    if ((m->message == WM_LBUTTONDOWN || m->message == WM_MOUSEWHEEL) && m->hwnd != hAc) acClose();
    if ((m->message == WM_MOUSEWHEEL || m->message == WM_MOUSEHWHEEL) && (m->hwnd == hEdit || m->hwnd == hLog) && !(GET_KEYSTATE_WPARAM(m->wParam) & MK_CONTROL)) {
        int hw = m->message == WM_MOUSEHWHEEL, sh = !hw && (GET_KEYSTATE_WPARAM(m->wParam) & MK_SHIFT);
        wheelScroll(m->hwnd, hw || sh, GET_WHEEL_DELTA_WPARAM(m->wParam), hw);
        return;
    }
    TranslateMessage(m); DispatchMessageW(m);
    if (m->message == WM_LBUTTONDOWN && m->hwnd == hEdit) acClose();
    if (m->message == WM_CHAR && m->hwnd == hEdit) acAfterChar((wchar_t)m->wParam);
    if (m->message == WM_KEYDOWN && m->hwnd == hEdit && (m->wParam == VK_BACK || m->wParam == VK_DELETE)) acRefilter();
    if (m->message == WM_LBUTTONDBLCLK && m->hwnd == hLog) { CHARRANGE cr; SendMessageW(hLog, EM_EXGETSEL, 0, (LPARAM)&cr); logJump((int)SendMessageW(hLog, EM_EXLINEFROMCHAR, 0, cr.cpMin)); }
}
/* 탐색기의 파일 아이콘 등록 (installer/jdh.iss 의 [Registry] 와 같은 내용): 업데이트는 파일만 바꾸고 설치 프로그램을 거치지 않으므로, 나중 버전에서 생긴 종류 (js · json · yml · txt …) 가 등록되지 않던 것을 Dev. 가 켜질 때 채움
 *   .jb · .jbl · .jbs 는 늘 · 나머지는 다른 프로그램이 기본으로 잡고 있지 않을 때만 · 이미 같으면 쓰지 않음 */
static int regStr(const wchar_t *sub, const wchar_t *name, const wchar_t *val) {   /* HKCU\Software\Classes\<sub> — 바꿨으면 1 */
    wchar_t p[200], cur[MAX_PATH * 2 + 32] = L""; DWORD sz = sizeof cur - sizeof(wchar_t), ty = 0; HKEY k; _snwprintf(p, 200, L"Software\\Classes\\%ls", sub); p[199] = 0;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, p, 0, NULL, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, NULL, &k, NULL)) return 0;
    int ch = RegQueryValueExW(k, name, NULL, &ty, (BYTE *)cur, &sz) || ty != REG_SZ || wcscmp(cur, val); if (ch) RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)val, (DWORD)((wcslen(val) + 1) * sizeof(wchar_t)));
    RegCloseKey(k); return ch;
}
static int regOwned(HKEY root, const wchar_t *sub, const wchar_t *name) {   /* 다른 프로그램이 잡고 있나 (지워진 프로그램의 남은 이름은 세지 않음) */
    HKEY k, q; wchar_t v[260] = L"", u[340]; DWORD sz = sizeof v - sizeof(wchar_t); if (RegOpenKeyExW(root, sub, 0, KEY_QUERY_VALUE, &k)) return 0;
    if (RegQueryValueExW(k, name, NULL, NULL, (BYTE *)v, &sz)) v[0] = 0; RegCloseKey(k);
    if (!v[0] || !wcsncmp(v, L"JawBreaker.", 11) || (RegOpenKeyExW(HKEY_CLASSES_ROOT, v, 0, KEY_QUERY_VALUE, &q) && (_snwprintf(u, 340, L"Software\\Classes\\%ls", v), RegOpenKeyExW(HKEY_CURRENT_USER, u, 0, KEY_QUERY_VALUE, &q)))) return 0;
    RegCloseKey(q); return 1;
}
static void regIcons(const wchar_t *root) {   /* root = 설치 폴더 */
    static const struct { const wchar_t *id, *desc, *ico, *ext; int own; } T_[] = {
        {L"JawBreaker.Jb", L"JawBreaker 코드", L"jb", L".jb.jbl", 1}, {L"JawBreaker.Jbs", L"JawBreaker 프로젝트", L"jbs", L".jbs", 1},
        {L"JawBreaker.C", L"C 코드", L"c", L".c.h", 0}, {L"JawBreaker.Cpp", L"C++ 코드", L"cpp", L".cpp.cc.cxx.hpp", 0}, {L"JawBreaker.Js", L"JavaScript 코드", L"js", L".js.mjs", 0},
        {L"JawBreaker.Json", L"JSON · YAML 파일", L"json", L".json.yml.yaml", 0}, {L"JawBreaker.Text", L"글 파일", L"file", L".txt.md.log.csv.ini.cfg.xml", 0}};
    int ch = 0; wchar_t s[200], v[MAX_PATH * 2 + 32];
    for (int i = 0; i < (int)(sizeof T_ / sizeof T_[0]); i++) {
        _snwprintf(v, MAX_PATH * 2, L"%ls\\bin\\icons\\%ls.ico", root, T_[i].ico); if (GetFileAttributesW(v) == INVALID_FILE_ATTRIBUTES) continue;
        ch |= regStr(T_[i].id, NULL, T_[i].desc); _snwprintf(s, 200, L"%ls\\DefaultIcon", T_[i].id); ch |= regStr(s, NULL, v);
        _snwprintf(s, 200, L"%ls\\shell\\open\\command", T_[i].id); _snwprintf(v, MAX_PATH * 2, L"\"%ls\\bin\\jbdev.exe\" \"%%1\"", root); ch |= regStr(s, NULL, v);
        for (const wchar_t *e = T_[i].ext; e; ) { const wchar_t *n = wcschr(e + 1, L'.'); wchar_t x[16]; size_t L = n ? (size_t)(n - e) : wcslen(e); wcsncpy(x, e, L); x[L] = 0; e = n;
            _snwprintf(s, 200, L"%ls\\OpenWithProgids", x); ch |= regStr(s, T_[i].id, L"");
            _snwprintf(s, 200, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\%ls\\UserChoice", x);
            if (T_[i].own || (!regOwned(HKEY_CLASSES_ROOT, x, NULL) && !regOwned(HKEY_CURRENT_USER, s, L"ProgId") && (_snwprintf(s, 200, L"Software\\Classes\\%ls", x), !regOwned(HKEY_CURRENT_USER, s, NULL)))) ch |= regStr(x, NULL, T_[i].id); } }
    if (ch) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);   /* 탐색기가 바로 다시 그리게 */
}
/* Windows 「앱」 목록의 버전 · 이름을 지금 것으로 (jdh update 로 올리면 설치 때 적힌 값이 남아 있으므로 · 설치 프로그램이 만든 열쇠가 있을 때만) */
static void regSync(void) {
    HKEY k; if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{6B1E6C0E-5E0B-4B1B-9C0E-4A44483D4831}_is1", 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &k)) return;
    wchar_t nm[64]; _snwprintf(nm, 64, L"%ls", JDH_WIDEN(JDH_PRODUCT)); nm[63] = 0;   /* 이름만 (버전은 DisplayVersion 칸) */
    const wchar_t *names[2] = {L"DisplayVersion", L"DisplayName"}, *vals[2] = {JDH_VER_W, nm};
    for (int i = 0; i < 2; i++) {
        wchar_t cur[128] = L""; DWORD sz = sizeof cur, ty = 0;
        if (RegQueryValueExW(k, names[i], NULL, &ty, (BYTE *)cur, &sz) || wcscmp(cur, vals[i])) RegSetValueExW(k, names[i], 0, REG_SZ, (const BYTE *)vals[i], (DWORD)((wcslen(vals[i]) + 1) * sizeof(wchar_t)));
    }
    /* 설치된 바로 그 Dev. 일 때만 (다른 폴더에 풀어 쓰는 것이 설치본의 아이콘을 가로채지 않게) */
    wchar_t root[MAX_PATH] = L""; DWORD rs = sizeof root - sizeof(wchar_t); if (RegQueryValueExW(k, L"InstallLocation", NULL, NULL, (BYTE *)root, &rs)) root[0] = 0;
    size_t rl = wcslen(root); while (rl && root[rl - 1] == L'\\') root[--rl] = 0;
    if (rl && !_wcsnicmp(BINDIR, root, rl) && !_wcsicmp(BINDIR + rl, L"\\bin")) regIcons(root);
    RegCloseKey(k);
}
int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cl, int show) {
    (void)hp; (void)cl;
    cfgLoad(); fontsLoadAll(); pickLang(); uiLangApply();
    projVolEnv();   /* 프로젝트 볼륨 → Dev. 가 띄우는 게임 (JB_MASTER_VOL) */
    { wchar_t ev[8]; if (!GetEnvironmentVariableW(L"JDH_EXPERIMENTAL", ev, 8)) SetEnvironmentVariableW(L"JDH_EXPERIMENTAL", EXP_ON ? L"1" : L"0"); else EXP_ON = EXP_SET = ev[0] == L'1'; }   /* 실행 · 검사 · 빌드 (jdh · 실행기) 가 물려받음 */
    wchar_t exe[MAX_PATH]; DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) { fail(L"프로그램 위치를 알 수 없습니다."); return 1; }
    wcscpy(BINDIR, exe); { wchar_t *sl = wcsrchr(BINDIR, L'\\'); if (sl) *sl = 0; }
    if (!SELFTEST) regSync(); findNatDir();
    int argc = 0; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const wchar_t *openArg = NULL; int noUpdate = 0;
    for (int i = 1; i < argc; i++) {
        if (!wcscmp(argv[i], L"--no-update")) noUpdate = 1;
        else if (!wcscmp(argv[i], L"--no-plugins")) NOPLUG = 1;
        else if (!wcscmp(argv[i], L"--safe")) NOPLUG = SAFE = 1;
        else if (!wcscmp(argv[i], L"--shots") && i + 2 < argc) { SELFTEST = SHOTSONLY = 1; noUpdate = 1; openArg = argv[i + 1]; wcsncpy(SELFOUT, argv[i + 2], MAX_PATH - 1); i += 2; }
        else if (!wcscmp(argv[i], L"--emushot") && i + 2 < argc) { SELFTEST = EMUSHOT = 1; noUpdate = 1; openArg = argv[i + 1]; wcsncpy(SELFOUT, argv[i + 2], MAX_PATH - 1); i += 2; }
        else if (!wcscmp(argv[i], L"--updshot") && i + 1 < argc) { wcsncpy(UPDSHOT, argv[++i], MAX_PATH - 1); if (i + 1 < argc && !wcscmp(argv[i + 1], L"repair")) { i++; UPDREP = 1; } }   /* 시험: 업데이트 창이 저절로 진행 · 끝나면 닫음 (0 = 바꿨음) */
        else if (!wcscmp(argv[i], L"--soloshot") && i + 2 < argc) { SOLOSHOT = 1; noUpdate = 1; openArg = argv[i + 1]; wcsncpy(SELFOUT, argv[i + 2], MAX_PATH - 1); i += 2; }   /* 시험: 파일 하나 열기 그림 */
        else if (!wcscmp(argv[i], L"--memtest") && i + 3 < argc) { SELFTEST = 1; noUpdate = 1; openArg = argv[i + 1]; wcsncpy(SELFOUT, argv[i + 2], MAX_PATH - 1); MEMTEST = _wtoi(argv[i + 3]); i += 3; }
        else if (!wcscmp(argv[i], L"--selftest") && i + 2 < argc) { SELFTEST = 1; noUpdate = 1; openArg = argv[i + 1]; wcsncpy(SELFOUT, argv[i + 2], MAX_PATH - 1); i += 2; }
        else openArg = argv[i];
    }
    if (UPDSHOT[0]) return (UPDREP ? updWindow("", 1) == 1 : checkUpdate(BINDIR)) ? 0 : 1;
    /* 새 버전 확인 — 업데이트했으면 (이 파일도 바뀌었을 수 있으니) 새 jbdev.exe 로 다시 시작 */
    if (!noUpdate && checkUpdate(BINDIR)) {
        static wchar_t again[MAX_PATH + 32]; _snwprintf(again, MAX_PATH + 32, L"\"%ls\" --no-update", exe); again[MAX_PATH + 31] = 0;
        STARTUPINFOW s2; PROCESS_INFORMATION p2; ZeroMemory(&s2, sizeof s2); s2.cb = sizeof s2; ZeroMemory(&p2, sizeof p2);
        if (CreateProcessW(exe, again, NULL, NULL, FALSE, 0, NULL, NULL, &s2, &p2)) { CloseHandle(p2.hThread); CloseHandle(p2.hProcess); return 0; }
    }
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (NATDIR[0]) { findDocs(); acLoad(); }
    createUI(hi);
    ShowWindow(hMain, SELFTEST ? SW_SHOWNORMAL : show); UpdateWindow(hMain);
    treeReload();
    envSnap();     /* 컴파일러 환경 변수 (플러그인이 바꿔도 자식을 띄울 때 되돌림) */
    { int pre = 0; for (int i = 1; i < argc; i++) if (argv[i][0] != L'-') { DWORD fa = GetFileAttributesW(argv[i]); if (fa != INVALID_FILE_ATTRIBUTES && !(fa & FILE_ATTRIBUTE_DIRECTORY)) pre = 1; }
      if (!pre || SELFTEST) plLoadAll(); }   /* 플러그인 (설정 창에서 켠 것) · 파일 하나만 연 순정 편집기는 플러그인 없이 */
    if (!SELFTEST) { autosaveArm(); dirsyncArm(); } if (AMBON && !SELFTEST) { if (!ambPlay()) AMBON = 0; }   /* 자동 저장 · 앰비언트 음악 */
    if (envGuard()) logLine(L"⚠ 플러그인이 컴파일러 설정 (%ls) 을 바꾸려 해 되돌렸습니다", ENVBAD);
    if (SELFTEST && openArg) {   /* 시험: 시작 창 그림 (최근 목록에 이 프로젝트) */
        wchar_t full[MAX_PATH]; if (GetFullPathNameW(openArg, MAX_PATH, full, NULL)) recentAdd(full);
        showWelcome(1); MSG pm; DWORD t0 = GetTickCount(); while (GetTickCount() - t0 < 500) { while (PeekMessageW(&pm, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&pm); DispatchMessageW(&pm); } Sleep(20); }
        wchar_t sp[MAX_PATH + 16]; _snwprintf(sp, MAX_PATH + 16, L"%ls-welcome.bmp", SELFOUT); sp[MAX_PATH + 15] = 0; saveShot(sp);
    }
    if (openArg && !SELFTEST) { DWORD fa = GetFileAttributesW(openArg); if (fa != INVALID_FILE_ATTRIBUTES && !(fa & FILE_ATTRIBUTE_DIRECTORY)) SOLO = 1; }   /* 파일 하나 = 순정 편집기 (프로젝트 없이) */
    if (SOLO) { wchar_t full[MAX_PATH]; if (!GetFullPathNameW(openArg, MAX_PATH, full, NULL)) wcsncpy(full, openArg, MAX_PATH - 1);
        EXPL = 0; LOGV = 0; HIDEP[JDH_PANE_STRIP] = 1; showWelcome(0); if (openFile(full, 0) < 0) { DestroyWindow(hMain); return 1; } layout(); setTitle(); enableButtons();
        if (SOLOSHOT) { stPump(900); wchar_t sp[MAX_PATH + 16]; _snwprintf(sp, MAX_PATH + 16, L"%ls.bmp", SELFOUT); sp[MAX_PATH + 15] = 0; saveShot(sp); DestroyWindow(hMain); return 0; } }
    else if (openArg) openProject(openArg);   /* 0.9.5a: 지난 프로젝트를 다시 열지 않고 늘 시작 창부터 — 프로젝트를 주고 열었을 때 (jdh open · 더블클릭 · 시험) 만 바로 엶 */
    if (!PROJ[0] && !SOLO) showWelcome(1);
    if (EMUSHOT) { if (!PROJ[0]) { DestroyWindow(hMain); return 2; } emuShot(); return 0; }
    if (MEMTEST) { if (!PROJ[0]) { DestroyWindow(hMain); return 2; } memTest(MEMTEST); DestroyWindow(hMain); plStopAll(); return 0; }
    if (SELFTEST) { if (!PROJ[0]) { DestroyWindow(hMain); return 2; } logLine(L"[selftest] natdir=%ls docs=%d ac=%d", NATDIR, NDOC, NACI); logLine(L"[selftest] plugins loaded=%d cmds=%d panels=%d", NPLOAD, NPLC, NPLP); logLine(L"[selftest] cv windows=%d", NCVW); selftestNext(); }
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0)) handleMsg(&m);
    plStopAll(); ambClose();
    LocalFree(argv);
    return 0;
}
