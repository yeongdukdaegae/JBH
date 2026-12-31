/* jdh_plugin.h — JawBreaker Dev. 플러그인 (C 로 만든 DLL · Windows · API 2 = 0.9.3)
 *
 *   ★ OS 공통 (0.10.1 · API II 에 덧붙임 · JDH_HAS_PORTABLE(h)): 같은 소스가 Windows · 리눅스 (· 맥) Dev. 에서 돎
 *     글 = UTF-8 (char *) · 색 = JdhColor (uint32_t) · 창 = 번호 (Dev. 가 만들고 cv* 로 그림) — 아래 「OS 공통」 칸
 *       (u* · cv*) 만 쓰면 됨
 *     wchar_t 는 OS 마다 크기가 달라 (Windows 2 바이트 UTF-16 · 리눅스 · 맥 4 바이트 UTF-32) OS 공통 칸에서는 쓰지 않음
 *     리눅스 Dev.: ~/.config/jdh/plugins/<id>/<id>.so · Win32 칸 (main · edit · panel · view · key · paint · side …) 은 NULL
 *     .jbp 하나에 "dll" (Windows) · "so" (리눅스) · "dylib" (맥) 을 함께 — Dev. 가 맞는 것을 고름 · jdh plugin build --all
 *     예제 = sdk/plugins/cvdemo (wchar_t 없이 u* · cv* 만)
 *   플러그인 = %APPDATA%\JDH\plugins\<이름>.dll — Dev. 의 설정 창 「중요 설정」 에서 켜면 다음에 열 때부터 불러옵니다.
 *   격리가 없습니다: 플러그인은 Dev. 와 같은 프로세스 · 같은 권한으로 돕니다 (창 핸들을 받아 에디터 자체를 고칠 수도 있음).
 *   잘못된 플러그인 때문에 Dev. 가 열리지 않으면 Shift 를 누른 채 열거나 jbdev.exe --no-plugins 로 엽니다 (플러그인을
 *     불러오지 않음).
 *
 *   만들기:  jdh plugin new 이름 [--cpp] → 이름/이름.c (C++ 는 이름.cpp · 이 헤더를 씀)
 *            jdh plugin build 이름      → 이름/이름.dll (zig · x86_64-windows-gnu · .cpp · .cc · .cxx 가 있으면 zig
 *              c++ 로 링크)
 *
 *   C · C++ 공용: 이 헤더는 C 와 C++ 에서 똑같이 씁니다 (JDH_PLUGIN = C++ 에서는 extern "C" · 아래 init · stop 선언도
 *     extern "C").
 *   C++ 예외는 Dev. 로 넘기지 마십시오 (명령 · 사건 · 창 프로시저 안에서 try / catch) — 넘어가면 Dev. 가 꺼집니다.
 *            jdh plugin install 이름/이름.dll   → %APPDATA%\JDH\plugins 에 복사 (켜기는 설정 창에서)
 *
 *   플러그인이 내보내는 함수:
 *     JDH_PLUGIN int  jdh_plugin_init(const JdhHost *h);   반드시 · 0 을 돌려주면 불러오지 않음 (h 는 Dev. 가 끝날
 *       때까지 유효)
 *     JDH_PLUGIN void jdh_plugin_stop(void);               있으면 · Dev. 가 닫힐 때
 *
 *   멈춤: 플러그인의 코드가 Dev. 를 멈추게 하면 (잘못된 메모리 접근 · 잡지 않은 C++ 예외 · 불러오는 도중의 멈춤 ·
 *     끝나지 않는 init)
 *   다음에 Dev. 를 열 때 그 플러그인 (과 자식) 을 저절로 끄고 알립니다. 다시 켜는 것은 「중요 설정」 → 「플러그인 적용」.
 *   원인 찾기 = 멈춘 자리의 호출 스택에서 처음 만나는 플러그인 DLL — 스택이 거슬러 올라갈 수 있게 unwind 정보를
 *     지우지 마세요 (zig · clang 기본값이면 됨).
 *
 *   ★ 표준 플러그인 개발 API = API II (JDH_PLUGIN_API 2 · 0.9.3) — 새 플러그인은 이것으로 만듭니다 (jdh plugin new 의
 *     틀도 API II · 공식 플러그인 Emulator 도).
 *   플러그인 = 에디터 모드: API 2 부터 테마 · 코드 화면 교체 · 칸 숨기기 · 도구 막대 단추 · ☰ 메뉴 숨기기 · 키 ·
 *     그리기 훅으로
 *   에디터 모양을 통째로 바꿀 수 있습니다. 서로 부딪쳐 Dev. 가 망가지면 콘솔에서 jdh safe (안전 모드) 로 끄거나 지웁니다.
 *   단, 컴파일러는 바꾸지 못합니다: 검사 · 실행 · 빌드 (jdh · 실행기 · zig · SDK) 에 닿는 함수는 API 에 없고,
 *     컴파일러 환경 변수 (JDH_ZIG · JDH_SDK · JDH_RUNTIME …) 를
 *   고쳐도 Dev. 가 jdh · run.bat 를 띄우기 직전에 처음 값으로 되돌립니다. 플러그인이 바꾸는 것은 에디터뿐입니다.
 *   API 2 의 칸은 JdhHost 끝에 붙었으므로 h->api >= 2 일 때만 씁니다 (API 1 Dev. 에서는 없음).
 *
 *   글자는 모두 UTF-16 (wchar_t) · Dev. 가 돌려준 문자열 중 text() 의 것만 h->free 로 풉니다 · 나머지는 Dev. 의 것
 *     (다음 부름까지 유효).
 *   모든 함수는 Dev. 의 UI 스레드에서만 부릅니다 (명령 · 사건 · 창 메시지 안에서).
 */
#ifndef JDH_PLUGIN_H
#define JDH_PLUGIN_H
#ifdef _WIN32
#include <windows.h>
#else /* 리눅스 Dev. (src/linux/jbdev.c) — 같은 JdhHost 를 쓰도록 Win32 이름만 빈 꼴로 (그 칸은 리눅스에서 NULL) · 글자는 wchar_t (리눅스는 UTF-32) */
#include <stdint.h>
typedef void *HWND;
typedef void *HDC;
typedef void *HMODULE;
typedef unsigned int UINT;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM;
typedef uint32_t COLORREF;

typedef struct {
    long left, top, right, bottom;
} RECT;
#ifndef RGB
#define RGB(r, g, b) \
    ((COLORREF)(((unsigned)(r) & 255) | (((unsigned)(g) & 255) << 8) | \
                (((unsigned)(b) & 255) << 16))) /* Windows 와 같은 차례 (빨강 = 낮은 바이트) */
#endif
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <wchar.h>
#ifdef __cplusplus
extern "C" {
#endif

#define JDH_PLUGIN_API 2
#ifdef _WIN32
#define JDH_EXPORT__ __declspec(dllexport)
#else
#define JDH_EXPORT__ __attribute__((visibility("default"))) /* 리눅스 .so — dlsym 이 찾음 */
#endif
#ifdef __cplusplus
#define JDH_PLUGIN extern "C" JDH_EXPORT__ /* C++ 에서도 이름이 바뀌지 않게 (GetProcAddress · dlsym 이 찾음) */
#else
#define JDH_PLUGIN JDH_EXPORT__
#endif

/* 사건 (on 으로 받음) — arg 는 그 파일 · 프로젝트 경로 (없으면 L"") */
enum {
    JDH_EV_PROJECT = 1, /* 프로젝트를 엶 (arg = 폴더) */
    JDH_EV_OPEN, /* 파일을 탭으로 엶 (arg = 경로) */
    JDH_EV_SAVE, /* 파일을 저장함 (arg = 경로) */
    JDH_EV_RUN, /* ▶ 실행을 시작함 (arg = 프로젝트) */
    JDH_EV_RUNEND, /* 실행이 끝남 (arg = 종료 코드 글자) */
    JDH_EV_THEME, /* 테마를 바꿈 (arg = L"0" 기본 · L"1" 다크 · L"2" 라이트 · L"3" 부터 = theme() 로 넣은 테마) */
    JDH_EV_CLOSE, /* Dev. 를 닫음 */
    JDH_EV_TAB, /* (API 2) 보이는 탭이 바뀜 (arg = 경로 · 탭 없음 = L"") — view() 의 창은 이때 h->text() 로 다시 읽음 */
    JDH_EV_OPTION, /* 설정 「표시」 탭에서 option 체크 상자를 바꿈 (arg = 키) */
    JDH_EV_FOCUS
}; /* Dev. 창으로 돌아옴 (다른 프로그램에서 · arg = "") — 밖에서 바뀐 파일 · Git 상태를 다시 읽을 때 */

/* 색 (color 로 받음 · COLORREF) — PANEL2 부터 API 2 */
enum {
    JDH_C_BG,
    JDH_C_PANEL,
    JDH_C_TEXT,
    JDH_C_DIM,
    JDH_C_ACCENT,
    JDH_C_LINE,
    JDH_C_PANEL2,
    JDH_C_DEEP,
    JDH_C_ACCENT2,
    JDH_C_KEYWORD,
    JDH_C_TYPE,
    JDH_C_STRING,
    JDH_C_NUMBER,
    JDH_C_COMMENT,
    JDH_C_CODE,
    JDH_C_ERROR
};

/* (API 2) 테마 — theme() 로 넣으면 설정 창 「표시」 탭의 테마 단추 줄에 나옴 · 고른 것은 dev-settings.txt 의 ptheme=
 *   (이름) 에 기억
   (그 플러그인이 꺼졌거나 안전 모드면 원래 테마로) · 색 = COLORREF (RGB(r, g, b)) · JDH_NOCOLOR = 바탕 테마 (light 면
     라이트 · 아니면 기본) 의 색 */
/* 색 = 0x00BBGGRR (Windows COLORREF · RGB(r, g, b) 와 같은 차례) · 크기가 OS 마다 같도록 uint32_t (Windows 에서는
 * unsigned long 과 같은 4 바이트라 예전 플러그인 그대로) */
typedef uint32_t JdhColor;
#define JDH_NOCOLOR ((JdhColor)0xFFFFFFFFu)

typedef struct JdhTheme {
    const wchar_t *name; /* 단추 이름 (짧게) */
    int light; /* 1 = 밝은 테마 (창 제목 줄 · 스크롤 막대 · 파일 대화 상자가 밝게) */
    /* 화면: 0 편집기 바탕 · 1 도구 창 · 막대 · 2 칸 · 강조 · 3 나눔 줄 · 4 글자 · 5 흐린 글자 · 6 강조 글자 · 7
     * 테두리 · 주 단추 · 8 고른 줄 */
    JdhColor ui[9];
    /* 글자: 0 형식 (민트) · 1 오류 (빨강) · 2 키워드 (분홍) · 3 문자열 (노랑) · 4 숫자 (보라) · 5 파랑 · 6 주황 · 7
     * 로그 시각 · 8 주석 · 9 보통 코드 글자 */
    JdhColor syn[10];
} JdhTheme;

/* (API 2) 숨길 수 있는 칸 (hide) */
enum {
    JDH_PANE_TOOLBAR = 1, /* 맨 위 도구 막대 (☰ · 프로젝트 · ▶ ✓ ■ ⚙ — 숨기면 단축키 · 플러그인 명령으로만) */
    JDH_PANE_STRIP, /* 왼쪽 도구 창 줄 */
    JDH_PANE_PROJECT, /* 프로젝트 도구 창 (+ 플러그인 도구 창) */
    JDH_PANE_TABS, /* 탭 줄 */
    JDH_PANE_GUTTER, /* 줄 번호 */
    JDH_PANE_LOG, /* 아래 디버그 로그 */
    JDH_PANE_STATUS, /* 맨 아래 상태 줄 */
    JDH_PANE_RIGHT
}; /* 오른쪽 도구 창 줄 + 사이드바 (side) */

/* (API 2) ☰ 메뉴의 Dev. 항목 (menuHide) */
enum {
    JDH_M_NEWFILE = 1,
    JDH_M_NEWPROJECT,
    JDH_M_OPEN,
    JDH_M_SAVE,
    JDH_M_CLOSEPROJECT,
    JDH_M_CHECK,
    JDH_M_HTML,
    JDH_M_EXE,
    JDH_M_APK,
    JDH_M_RUNASK,
    JDH_M_PORT,
    JDH_M_SETTINGS,
    JDH_M_EXPLORE,
    JDH_M_CONSOLE
};

typedef void (*JdhCmdFn)(void *ud);
typedef void (*JdhEvFn)(int ev, const wchar_t *arg, void *ud);
/* (API 2) 1 = 먹음 (Dev. 는 그 키를 처리하지 않음) */
typedef int (*JdhKeyFn)(UINT msg, WPARAM wp, LPARAM lp, HWND to, void *ud);
/* (API 2) 주 창 바탕 (도구 막대 · 도구 창 줄 · 머리) 을 Dev. 가 그린 뒤 */
typedef void (*JdhPaintFn)(HDC dc, const RECT *client, void *ud);
/* (API II 에 덧붙임) OS 공통 — 어디서나 그리기: Dev. 가 그 창을 만들고 그림 · 플러그인은 그리기 · 입력 함수만 → 같은
 * 소스가 Windows · 리눅스 Dev. 에서 돎 (JDH_HAS_PORTABLE) */
typedef struct JdhCanvas JdhCanvas; /* 그리기 대상 (그리기 함수 안에서만 유효 · 좌표 = 그 창 안 · 픽셀) */

/* JdhInput.kind · DROP = 파일을 끌어 놓음 (text = 경로 UTF-8 · x y = 놓은 자리 · 지금은 Windows Dev. 만) */
enum {
    JDH_IN_DOWN = 1,
    JDH_IN_UP,
    JDH_IN_MOVE,
    JDH_IN_WHEEL,
    JDH_IN_KEY,
    JDH_IN_CHAR,
    JDH_IN_LEAVE,
    JDH_IN_SIZE,
    JDH_IN_DROP
};

enum { JDH_MOD_SHIFT = 1, JDH_MOD_CTRL = 2, JDH_MOD_ALT = 4 };

enum {
    JDH_K_ENTER = 1,
    JDH_K_ESC,
    JDH_K_BACK,
    JDH_K_DELETE,
    JDH_K_TAB,
    JDH_K_LEFT,
    JDH_K_RIGHT,
    JDH_K_UP,
    JDH_K_DOWN,
    JDH_K_HOME,
    JDH_K_END,
    JDH_K_PGUP,
    JDH_K_PGDN,
    JDH_K_F1 = 0x100
}; /* F1 ~ F12 = JDH_K_F1 + 0 ~ 11 · 글자 키는 JDH_IN_CHAR 로 */

enum { JDH_F_UI, JDH_F_BOLD, JDH_F_CODE }; /* 글꼴 */

typedef struct JdhInput {
    int kind; /* JDH_IN_* */
    int x, y; /* 마우스 자리 (그 창 안) */
    int button; /* 1 왼쪽 · 2 가운데 · 3 오른쪽 */
    int wheel; /* JDH_IN_WHEEL: + 위 · − 아래 (한 칸 = 1) */
    /* JDH_IN_KEY: JDH_K_* · Ctrl · Alt 와 같이 누른 글자 · 숫자 키 = 'A' ~ 'Z' · '0' ~ '9' (대문자 ASCII) */
    unsigned key;
    const char *text; /* JDH_IN_CHAR: 친 글자 (UTF-8 · 한글 입력 · 이모지 포함) */
    int mods; /* JDH_MOD_* */
    int w, h; /* 그 창의 크기 (늘) */
} JdhInput;

/* 창 전체를 그림 (바탕은 Dev. 가 JDH_C_PANEL 로 칠해 둠) */
typedef void (*JdhDrawFn)(JdhCanvas *cv, int w, int h, void *ud);
/* 1 = 다시 그림 · | JDH_EAT = 그 키를 Dev. 가 처리하지 않음 (Ctrl · Alt 조합 — 글자 · 숫자 · Enter — 그 창을 누른 뒤)
 * */
typedef int (*JdhInputFn)(const JdhInput *in, void *ud);
#define JDH_EAT 2
typedef void (*JdhEvFnU)(int ev, const char *arg, void *ud); /* OS 공통 사건 (arg = UTF-8) */
/* uMenu: 고른 줄 번호 (0 부터 · 구분선 빼고 · 안 고름 = -1) */
typedef void (*JdhPickFn)(int index, void *ud);
typedef void (*JdhAskFn)(const char *text, void *ud); /* uAsk: 적은 글 (UTF-8 · 취소 = NULL) */
/* uSpawn: 끝남 — 종료 코드 (못 띄움 = -1 · 끊음 = -2) · 출력 (UTF-8 · 끝 64 KB) */
typedef void (*JdhSpawnFn)(int code, const char *out, void *ud);

typedef struct JdhHost {
    int api; /* JDH_PLUGIN_API */
    const wchar_t *version; /* Dev. 버전 (예: L"0.9.2") */
    /* 에디터 자체 — 창 핸들 (서브클래싱 · 메시지 · 그리기로 무엇이든 고칠 수 있음 · 책임은 플러그인에) */
    HWND main, edit, logView, tree; /* 주 창 · 코드 칸 (RichEdit) · 로그 칸 (RichEdit) · 프로젝트 트리 (TreeView) */
    /* 로그 · 상태 줄 */
    void (*log)(const wchar_t *text); /* 디버그 로그 칸에 한 줄 */
    void (*status)(const wchar_t *text); /* 아래 경로 줄 오른쪽 알림 */
    /* ☰ 메뉴 · 단축키 명령 — keys = L"Ctrl+Shift+K" · L"Alt+F9" · L"F12" (NULL = 단축키 없음) · 돌려준 값 = 명령 번호
     * (0 = 실패) */
    int (*command)(const wchar_t *menu, const wchar_t *keys, JdhCmdFn fn, void *ud);
    /* 편집 중인 글 (지금 탭) — 위치는 글자 단위 (줄바꿈 = 한 글자) */
    wchar_t *(*text)(void); /* 전체 글 (h->free 로 풂 · 탭이 없으면 NULL) */
    void (*setText)(const wchar_t *t); /* 전체 바꿈 (되돌리기 한 번) */
    void (*selection)(int *start, int *end); /* 선택 영역 (커서면 start == end) */
    void (*select)(int start, int end);
    void (*replace)(const wchar_t *t); /* 선택 영역을 바꿈 (커서면 끼워 넣음) */
    const wchar_t *(*file)(void); /* 지금 탭의 파일 경로 (L"" = 없음) */
    const wchar_t *(*project)(void); /* 연 프로젝트 폴더 (L"" = 없음) */
    int (*open)(const wchar_t *path); /* 파일을 탭으로 엶 (1 = 됨) */
    /* 자동완성 · 내장 설명서 */
    void (*complete)(const wchar_t *lib, const wchar_t *label, const wchar_t *detail, const wchar_t *insert,
                     const wchar_t *doc);
    /* lib = Use 의 라이브러리 이름 (별칭. 뒤에 나옴 · L"jawbreaker" = 늘)
                                                * · insert 의 $0 = 커서 자리 */
    void (*doc)(const wchar_t *title,
                const wchar_t *text); /* 탐색기 맨 아래 「내장 설명서」 에 읽기 전용 쪽 (title.jbl) */
    /* 도구 창 — 왼쪽 도구 창 줄에 아이콘 (icon = 글자 하나 · 그림 문자) · 누르면 프로젝트 창 자리에 그 창 · 돌려준
     * HWND 안에 자식 창을 만들어 씀 */
    /* 그 창의 단추 · 칸 알림 (WM_COMMAND) 을 받으려면 플러그인이 이 창을 서브클래싱 (SetWindowLongPtrW GWLP_WNDPROC)
     * */
    HWND (*panel)(const wchar_t *title, const wchar_t *icon);
    /* 사건 */
    void (*on)(JdhEvFn fn, void *ud);
    void (*free)(void *p);
    JdhColor (*color)(int which); /* JDH_C_* — 지금 테마의 색 */
    /* ---- API 2 · h->api >= 2 일 때만 ---- */
    /* 테마를 넣음 → 번호 (3 부터 · 0 = 실패 · 최대 16) · init 안에서 부르면 Dev. 가 바로 그 테마로 열 수 있음 */
    int (*theme)(const JdhTheme *t);
    HWND(*view)
    (const wchar_t *
         exts); /* 코드 화면 교체: exts = L".jb;.jbl" 같은 확장자 목록 · 그 파일 탭이 보이면 코드 칸 (+ 줄 번호) 대신 돌려준 창이 같은 자리에
                                                  · 글은 그대로 코드 칸에 있음 (숨겨짐) → h->text() 로 읽고
                                                    h->setText() 로 바꾸면 저장 표시 · 되돌리기 · Ctrl+S 가 평소처럼
                                                    됨 · JDH_EV_TAB 에서 다시 읽음 */
    void (*viewOn)(HWND view, int on); /* view() 창을 켜고 끔 (0 = 평소 코드 칸으로 · 「코드로 보기」 단추 등) */
    void (*hide)(int pane, int hidden); /* JDH_PANE_* 를 숨김 (1) · 다시 보임 (0) */
    /* 도구 막대 「셸 열기」 왼쪽에 단추 (icon = 글자 하나 · 그림 문자 · tip = 마우스를 올리면 상태 줄에) · 번호 (0 =
     * 실패 · 최대 8) */
    int (*button)(const wchar_t *icon, const wchar_t *tip, JdhCmdFn fn, void *ud);
    void (*menuHide)(int item, int hidden); /* ☰ 메뉴의 Dev. 항목 JDH_M_* 를 숨김 (단축키는 그대로) */
    /* 키 훅: WM_KEYDOWN · WM_SYSKEYDOWN · WM_CHAR 를 Dev. 보다 먼저 (to = 받을 창) */
    void (*key)(JdhKeyFn fn, void *ud);
    void (*paint)(JdhPaintFn fn, void *ud); /* 그리기 훅 (주 창) */
    void (*relayout)(void); /* 배치를 다시 (플러그인이 창을 옮긴 뒤 · hide 는 스스로 함) */
    /* 플러그인 탭: 파일이 아닌 탭 (title = 탭 이름 · 읽기 전용) — 그 탭이 보이면 코드 칸 자리에 돌려준 창 · 닫을 수
     * 있음 (✕) */
    HWND (*tabView)(const wchar_t *title);
    /* 그 탭을 탭 줄에 엶 (없으면 맨 앞에 넣음 · show = 1 이면 그 탭으로 · 0 = 넣기만) — JDH_EV_PROJECT 에서 부르면
     * 「늘 있는 탭」 */
    void (*tabOpen)(HWND view, int show);
    /* ---- 실행 · 위계 (API II 에 덧붙임 · 이 칸이 NULL 이 아닐 때만) ---- */
    void (*runEnv)(
        const wchar_t *name,
        const wchar_t *
            value); /* ▶ · 🐞 실행에만 넘길 환경 변수 — 이름은 JDH_RUN_ 로 시작해야 함 (그 밖은 무시 · 컴파일러 설정은 못 바꿈) · value NULL · "" = 지움
                                                  · JDH_EV_RUN 안에서 바꾸면 그 실행에 들어감 · 실행기가 읽는 이름:
                                                    EMBED · CTRL · REC · PLAY · PLAYTO · SEED · DATA · SNAP
                                                    (runtime/src/emu.c) */
    int (*run)(void); /* ▶ 와 같음 (저장 → 실행 · 1 = 시작함) */
    void (*stop)(void); /* ■ 와 같음 */
    int (*running)(void); /* 실행 중이면 1 */
    /* 불러온 다른 플러그인 (부모 등) 의 DLL → GetProcAddress 로 그 플러그인이 내보낸 함수 · 없으면 NULL */
    HMODULE (*plugin)(const wchar_t *id);
    /* ---- 오른쪽 사이드바 (API II 에 덧붙임 · 이 칸이 NULL 이 아닐 때만) ---- */
    HWND(*side)
    (const wchar_t *title,
     const wchar_t *
         icon); /* 오른쪽 도구 창 줄에 아이콘 · 누르면 편집기 오른쪽에 펼침 / 다시 누르거나 머리의 — 로 접음 · 폭은 왼쪽 가장자리를 끌어 바꿈
                                                  (폭 · 펼쳐 둔 것은 dev-settings 에 기억) · 돌려준 HWND 안에 자식
                                                    창을 만들어 씀 (크기가 바뀌면 WM_SIZE) */
    void (*sideOn)(HWND side, int on); /* 펼침 (1) · 접음 (0) */
    int (*sideShown)(HWND side); /* 펼쳐져 있으면 1 */
    /* ---- 표시 설정 · 사이드바 전체화면 (API II 에 덧붙임 · 이 칸이 NULL 이 아닐 때만) ---- */
    int (*option)(
        const wchar_t *key, const wchar_t *label,
        int def); /* 설정 창 「표시」 탭의 「플러그인」 줄에 체크 상자 (label = 보일 글) · 지금 값 (처음 = def · dev-settings 에 기억)
                                                  · key 는 "플러그인id.이름" 꼴 권장 · 바꾸면 JDH_EV_OPTION (arg =
                                                    key) · init 안에서 부름 */
    int (*optGet)(const wchar_t *key); /* 지금 값 (없으면 0) */
    void (*sideMax)(
        HWND side,
        int on); /* 사이드바 전체화면 (편집기 · 탭 자리를 덮음 · 디버그 로그는 가리지 않음) · 0 = 되돌림 — 사용자는 머리의 □ 단추로도
                                                  · 2 = 프로젝트 창 · 디버그 로그까지 덮음 (예전 Dev. 는 1 처럼) */
    /* ---- 언어 (0.9.5 · API II 에 덧붙임 · JDH_HAS_LANG(h) 일 때만 — 아래 jdhTr 이 알아서 확인) ----
     *   글은 코드에 두지 않고 언어 파일로: plugins\<id>\lang\<언어>.json = {"KEY": "글", …} (UTF-8 · 언어 = ko · en ·
     *     ja · zh-CN · zh-TW)
     *   찾는 차례: Dev. 의 지금 언어 → en → ko → key 그대로 · jdh plugin pack 이 lang\ 폴더도 .jbp 에 넣음 */
    const wchar_t *(*lang)(void); /* Dev. 의 지금 언어 코드 (L"ko" · L"en" · L"ja" · L"zh-CN" · L"zh-TW") */
    const wchar_t *(*tr)(
        const wchar_t *id,
        const wchar_t *
            key); /* id = 플러그인 id (plugin.json 의 "id" = 폴더 이름) · 돌려준 글은 Dev. 의 것 (Dev. 가 닫힐 때까지 유효) */
    /* ---- 플러그인 설정 단추 (0.9.5a · API II 에 덧붙임 · JDH_HAS_SETTING(h) 일 때만) ---- */
    int (*setting)(
        const wchar_t *label, JdhCmdFn fn,
        void *
            ud); /* 설정 창 「기능」 탭의 「플러그인 설정」 줄에 단추 (label = 보일 글) · 누르면 fn (설정 창 위 · 제 창을 띄우려면 owner = GetActiveWindow())
                                                  · 번호 (0 = 실패 · 최대 16) · init 안에서 부름 */
    /* ---- 폴더 아래 창 (0.9.7a · JDH_HAS_BELOW(h) 일 때만) ---- */
    /* 왼쪽 도구 창 줄의 폴더 아이콘 아래 아이콘으로 여는 창 (프로젝트 자리 · 제목 줄은 Dev. 가 그림 · 처음엔 숨김 ·
     * 최대 4) — 단추 · 칸 알림을 받으려면 서브클래스 */
    HWND (*below)(const wchar_t *title);
    /* 쓸 수 있음 (1) · 없음 (0) — 아이콘은 플러그인 탭을 보고 있을 때만 (코드 탭에서는 아이콘 · 창 모두 안 보임) */
    void (*belowOn)(HWND w, int on);
    /* ---- OS 공통 (0.10.1 · API II 에 덧붙임 · JDH_HAS_PORTABLE(h) 일 때만) — 같은 소스가 Windows · 리눅스 Dev. 에서 돎 ----
     *   글 = UTF-8 (char *) · 위치 = 바이트 (UTF-8) · 색 = JdhColor · 돌려준 글 중 uText 의 것만 h->free · 나머지는
     *     Dev. 의 것 (다음 부름까지 유효)
     *   그 밖에 OS 와 상관없는 칸 (run · stop · running · hide · menuHide · relayout · free) 은 그대로 씀 */
    void (*uLog)(const char *text);
    void (*uStatus)(const char *text);
    int (*uCommand)(const char *menu, const char *keys, JdhCmdFn fn,
                    void *ud); /* 플러그인 메뉴 · 단축키 ("Ctrl+Shift+K" 꼴) · 번호 (0 = 실패) */
    int (*uButton)(const char *icon, const char *tip, JdhCmdFn fn, void *ud); /* 도구 막대 단추 */
    char *(*uText)(void); /* 지금 탭의 전체 글 (h->free · 탭이 없으면 NULL) */
    void (*uSetText)(const char *t);
    void (*uSelection)(int *start, int *end); /* 바이트 위치 (UTF-8) */
    void (*uSelect)(int start, int end);
    void (*uReplace)(const char *t);
    const char *(*uFile)(void); /* "" = 없음 */
    const char *(*uProject)(void);
    int (*uOpen)(const char *path);
    void (*uComplete)(const char *lib, const char *label, const char *detail, const char *insert, const char *doc);
    void (*uDoc)(const char *title, const char *text);
    void (*uOn)(JdhEvFnU fn, void *ud);
    const char *(*uLang)(void); /* "ko" · "en" · "ja" · "zh-CN" · "zh-TW" */
    const char *(*uTr)(const char *id, const char *key); /* plugins/<id>/lang/<언어>.json → en → ko → key */
    int (*uOption)(const char *key, const char *label, int def);
    int (*uOptGet)(const char *key);
    int (*uSetting)(const char *label, JdhCmdFn fn, void *ud);
    void (*uRunEnv)(const char *name, const char *value);
    /* JdhTheme 와 같은 차례 · JDH_NOCOLOR = 바탕 테마 */
    int (*uTheme)(const char *name, int light, const JdhColor ui[9], const JdhColor syn[10]);
    void *(*uPlugin)(const char *id); /* 불러온 다른 플러그인 (DLL · .so 핸들) */
    void *(*uSym)(void *plugin, const char *name); /* 그 플러그인이 내보낸 함수 (GetProcAddress · dlsym) */
    /* 어디서나 그리기 — 번호 (0 = 실패) 를 돌려줌 · draw 는 다시 그릴 때마다 · input 은 그 창 위의 마우스 · 그 창을
     * 누른 뒤의 키 */
    /* 왼쪽 도구 창 (panel 과 같은 자리) */
    int (*cvPanel)(const char *title, const char *icon, JdhDrawFn draw, JdhInputFn input, void *ud);
    /* 오른쪽 사이드바 (side 와 같은 자리) */
    int (*cvSide)(const char *title, const char *icon, JdhDrawFn draw, JdhInputFn input, void *ud);
    /* 플러그인 탭 (tabView 와 같은 자리 · cvShow 로 엶) */
    int (*cvTab)(const char *title, JdhDrawFn draw, JdhInputFn input, void *ud);
    void (*cvShow)(int id, int show); /* 탭 = 탭 줄에 엶 (show 1 = 그 탭으로) · 도구 창 · 사이드바 = 펼침 / 접음 */
    void (*cvRedraw)(int id); /* 다시 그려 달라고 (곧 draw 가 불림) */
    void (*cvFill)(JdhCanvas *cv, int x, int y, int w, int h, JdhColor color); /* h->color(JDH_C_*) · RGB(r, g, b) */
    void (*cvFrame)(JdhCanvas *cv, int x, int y, int w, int h, JdhColor color); /* 테두리 (1 px) */
    void (*cvLine)(JdhCanvas *cv, int x0, int y0, int x1, int y1, JdhColor color);
    /* y = 글자 줄의 위 · 끝 x 를 돌려줌 */
    int (*cvText)(JdhCanvas *cv, int x, int y, const char *s, JdhColor color, int font);
    int (*cvTextW)(JdhCanvas *cv, const char *s, int font); /* 글 너비 (px) */
    int (*cvLineH)(JdhCanvas *cv, int font); /* 한 줄 높이 (px) */
    /* 그리기 더 (도형 · 반투명 · 자르기 · 그림) — 공식 플러그인 (Styler · ModelList · LayerCake · Emulator) 을 옮기며 */
    /* 다각형 (xy = x0 y0 x1 y1 …) · 색 JDH_NOCOLOR = 그 부분 없음 · n = 2 면 선 (edge) */
    void (*cvPoly)(JdhCanvas *cv, const int *xy, int n, JdhColor fill, JdhColor edge);
    /* 둥근 사각형 (r = 모서리 반지름) */
    void (*cvRound)(JdhCanvas *cv, int x, int y, int w, int h, int r, JdhColor fill, JdhColor edge);
    void (*cvEllipse)(JdhCanvas *cv, int x, int y, int w, int h, JdhColor fill, JdhColor edge);
    void (*cvAlpha)(JdhCanvas *cv, int x, int y, int w, int h, JdhColor color,
                    int alpha); /* 반투명 칠 (alpha 0 ~ 255) */
    void (*cvLineT)(JdhCanvas *cv, int x0, int y0, int x1, int y1, int width, JdhColor color); /* 굵은 선 */
    void (*cvClip)(JdhCanvas *cv, int x, int y, int w, int h); /* 그 안에만 그림 · w < 0 = 풂 */
    /* 그림 (px = 0x00RRGGBB · pw × ph) 을 w × h 로 늘려 그림 */
    void (*cvImage)(JdhCanvas *cv, int x, int y, int w, int h, const uint32_t *px, int pw, int ph);
    int (*cvScale)(void); /* 화면 배율 % (100 = 96 dpi) — 칸 크기를 배율에 맞출 때 */
    /* JDH_F_* 를 다른 크기로 (px = 글자 높이 · 확대 · 축소) → 글꼴 번호 (cvText · cvTextW · cvLineH 의 font 에 씀) */
    int (*cvFont)(int font, int px);
    int (*uTimer)(int ms, JdhCmdFn fn, void *ud); /* 되풀이 타이머 (UI 스레드) · 번호 (0 = 실패) */
    void (*uTimerStop)(int id);
    void (*uMenu)(
        const char *items, JdhPickFn fn,
        void *
            ud); /* 마우스 자리에 작은 메뉴: "가\n나\n-\n다" (- = 구분선) → fn(고른 번호) · 줄 앞 탭 = 위 줄의 하위 메뉴 (옆에 붙어 펼침 · 번호는 고를 수 있는 줄만) · 「✓ 」 = 체크 (열 때 선택) */
    /* 한 줄 입력 상자 → fn(적은 글 · 취소 = NULL) */
    void (*uAsk)(const char *title, const char *init, JdhAskFn fn, void *ud);
    char *(*uClipGet)(void); /* 클립보드 글 (h->free · 없으면 NULL) */
    void (*uClipSet)(const char *text);
    void (*uPickFile)(
        int save, const char *title, const char *pattern, JdhAskFn fn,
        void *ud); /* 파일 고르기 창 (pattern = "*.jb;*.txt" · NULL = 모두) → fn(고른 경로 · 취소 = NULL) */
    /* 사이드바 전체화면: 1 = 편집기 · 탭 자리를 덮음 · 2 = 프로젝트 창 · 디버그 로그까지 · 0 = 되돌림 */
    void (*cvMax)(int id, int on);
    int (*cvShown)(int id); /* 그 창이 지금 보이면 1 (도구 창 · 사이드바 = 펼쳐짐 · 탭 = 보는 탭) */
    /* 그 창 안 (x, y, w, h) 에 OS 창을 둠 — 게임 창을 끼울 곳 (실행기의 JDH_RUN_EMBED) · Windows = HWND · 리눅스 =
     * X11 Window · w <= 0 = 숨김 · 0 = 실패 */
    uintptr_t (*cvNative)(int id, int x, int y, int w, int h);
    /* 프로그램을 뒤에서 실행 (창 없이 · 출력을 모음 · 끝나면 UI 스레드에서 fn) · argv[0] = 실행 파일 · 번호 (0 =
     * 실패) */
    int (*uSpawn)(const char *const *argv, const char *cwd, JdhSpawnFn fn, void *ud);
    void (*uSpawnKill)(int id); /* 끊음 (그 프로그램이 띄운 것까지) */
    const char *(*uJdhPath)(void); /* jdh 실행 파일 경로 ("" = 없음) */
    /* 사용자 설정 폴더 (Windows %APPDATA%\\JDH · 리눅스 ~/.config/jdh) — 플러그인 자료는 그 아래 */
    const char *(*uConfigDir)(void);
    /* ---- JDH_HAS_GITAPI(h) 일 때만 — 끝에만 덧붙임 ---- */
    /* 프로젝트 트리 항목에 색 · 오른쪽 글자 (M · A 등) — path = 프로젝트 기준 (/ 로 가름) · NULL = 모두 지움 · color
     * JDH_NOCOLOR = 그 항목만 지움 · 폴더는 안에 표시가 있으면 같은 색 */
    void (*uTreeMark)(const char *path, JdhColor color, const char *badge);
    void (*uStatusSlot)(const char *text); /* 상태 줄 오른쪽에 플러그인 칸 하나 ("" = 지움 · 플러그인마다 하나) */
    int (*uOpenProject)(const char *dir); /* 그 폴더를 프로젝트로 엶 (1 = 엶 · 0 = 못 엶) */
} JdhHost;

/* plugin.json 의 지원 판:  "jdhMin": "0.9.5", "jdhMax": "0.10"  — 이 Dev. 판이 밖이면 Dev. 가 불러오지 않고
 *   「플러그인 적용」 칸에 「지원 안 함」
 *   jdhMax 는 적은 자리까지만 견줌 ("0.10" = 0.10.x 모두 · "0.9.5" = 0.9.5a · 0.9.5b 도) · 둘 다 없으면 제한 없음 ·
 *     jdh plugin new 는 jdhMin (= 지금 판) 만 넣음 (최대 판은 필요할 때 직접) */
/* Dev. 판 ≥ A.B.C + 끝 글자 L (0 = 없음) */
static inline int jdhVerAtLeast__(const JdhHost *h, int A, int B, int C, wchar_t L) {
    if (!h || !h->version) return 0;
    int a = 0, b = 0, c = 0;
    wchar_t l = 0;
    const wchar_t *v = h->version;
    while (*v >= L'0' && *v <= L'9') a = a * 10 + *v++ - L'0';
    if (*v == L'.') v++;
    while (*v >= L'0' && *v <= L'9') b = b * 10 + *v++ - L'0';
    if (*v == L'.') v++;
    while (*v >= L'0' && *v <= L'9') c = c * 10 + *v++ - L'0';
    if (*v >= L'a' && *v <= L'z') l = *v;
    if (a != A) return a > A;
    if (b != B) return b > B;
    if (c != C) return c > C;
    return l >= L;
}

static inline int JDH_HAS_SETTING(const JdhHost *h) { return h && h->api >= 2 && jdhVerAtLeast__(h, 0, 9, 5, L'a'); }

/* OS 공통 칸 u* · cv* — Windows · 리눅스 Dev. 모두 */
static inline int JDH_HAS_PORTABLE(const JdhHost *h) { return h && h->api >= 2 && jdhVerAtLeast__(h, 0, 10, 1, 0); }

/* uTreeMark · uStatusSlot · uOpenProject · JDH_EV_FOCUS */
static inline int JDH_HAS_GITAPI(const JdhHost *h) { return h && h->api >= 2 && jdhVerAtLeast__(h, 0, 10, 2, 0); }

#define JDH_HAS_CANVAS JDH_HAS_PORTABLE

/* OS 공통 언어 파일: T("키") — 예전 Dev. 면 키 그대로 */
static inline const char *jdhTrU(const JdhHost *h, const char *id, const char *key) {
    const char *r = JDH_HAS_PORTABLE(h) && h->uTr ? h->uTr(id, key) : NULL;
    return r && *r ? r : key;
}

/* below · belowOn */
static inline int JDH_HAS_BELOW(const JdhHost *h) { return h && h->api >= 2 && jdhVerAtLeast__(h, 0, 9, 7, L'a'); }

/* 이 Dev. 에 lang · tr 칸이 있는지 (0.9.5 부터 · 예전 Dev. 의 JdhHost 에는 없음 — 그 칸을 읽으면 안 됨) */
static inline int JDH_HAS_LANG(const JdhHost *h) {
    if (!h || h->api < 2 || !h->version) return 0;
    int a = 0, b = 0, c = 0;
    const wchar_t *v = h->version;
    while (*v >= L'0' && *v <= L'9') a = a * 10 + *v++ - L'0';
    if (*v == L'.') v++;
    while (*v >= L'0' && *v <= L'9') b = b * 10 + *v++ - L'0';
    if (*v == L'.') v++;
    while (*v >= L'0' && *v <= L'9') c = c * 10 + *v++ - L'0';
    return a > 0 || b > 9 || (b == 9 && c >= 5);
}
#ifdef _WIN32
/* 예전 Dev. (0.9.4 이하 · lang · tr 칸 없음) 에서도 언어 파일을 쓰도록: 플러그인이 제 DLL 옆의 lang\<언어>.json 을 직접 읽음
 *   언어 = %APPDATA%\JDH\dev-settings.txt 의 lang= (없으면 ko) · 찾는 차례는 Dev. 와 같음 (그 언어 → en → ko) · 한 번
 *     읽어 둠 */
typedef struct {
    int n;
    wchar_t **k, **v;
} JdhTrTab__;

static inline wchar_t *jdhTrStr__(const char **pp) { /* "…" → 새 wchar 글 (\n \t \" \\ \/ \uXXXX) */
    const char *q = *pp;
    if (*q != '"') return NULL;
    q++;
    char *u = (char *)malloc(strlen(q) + 1);
    if (!u) return NULL;
    int n = 0;
    while (*q && *q != '"') {
        if (*q == '\\' && q[1]) {
            q++;
            char e = *q++;
            if (e == 'n') u[n++] = '\n';
            else if (e == 't') u[n++] = '\t';
            else if (e == 'r') u[n++] = '\r';
            else if (e == 'b') u[n++] = '\b';
            else if (e == 'f') u[n++] = '\f';
            else if (e == 'u') {
                unsigned c = 0;
                for (int i = 0; i < 4 && *q; i++, q++)
                    c = c * 16 + (unsigned)(*q <= '9' ? *q - '0' : (*q | 32) - 'a' + 10);
                if (c >= 0xD800 && c < 0xDC00 && q[0] == '\\' && q[1] == 'u') {
                    unsigned d = 0;
                    q += 2;
                    for (int i = 0; i < 4 && *q; i++, q++)
                        d = d * 16 + (unsigned)(*q <= '9' ? *q - '0' : (*q | 32) - 'a' + 10);
                    c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
                }
                if (c < 0x80) u[n++] = (char)c;
                else if (c < 0x800) {
                    u[n++] = (char)(0xC0 | c >> 6);
                    u[n++] = (char)(0x80 | (c & 63));
                } else if (c < 0x10000) {
                    u[n++] = (char)(0xE0 | c >> 12);
                    u[n++] = (char)(0x80 | (c >> 6 & 63));
                    u[n++] = (char)(0x80 | (c & 63));
                } else {
                    u[n++] = (char)(0xF0 | c >> 18);
                    u[n++] = (char)(0x80 | (c >> 12 & 63));
                    u[n++] = (char)(0x80 | (c >> 6 & 63));
                    u[n++] = (char)(0x80 | (c & 63));
                }
            } else u[n++] = e;
        } else u[n++] = *q++;
    }
    if (*q != '"') {
        free(u);
        return NULL;
    }
    *pp = q + 1;
    u[n] = 0;
    int m = MultiByteToWideChar(CP_UTF8, 0, u, -1, NULL, 0);
    wchar_t *w = (wchar_t *)malloc(sizeof(wchar_t) * (m > 0 ? m : 1));
    if (w) {
        w[0] = 0;
        if (m > 0) MultiByteToWideChar(CP_UTF8, 0, u, -1, w, m);
    }
    free(u);
    return w;
}

static inline void jdhTrLoad__(JdhTrTab__ *t, const wchar_t *file) {
    HANDLE f = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD sz = GetFileSize(f, NULL), rd = 0;
    if (sz > (1u << 20)) sz = 1u << 20;
    char *b = (char *)malloc(sz + 1);
    if (!b) {
        CloseHandle(f);
        return;
    }
    ReadFile(f, b, sz, &rd, NULL);
    CloseHandle(f);
    b[rd] = 0;
    const char *q = b;
    while (*q && *q != '{') q++;
    if (*q) q++;
    for (;;) {
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n' || *q == ',') q++;
        wchar_t *k = jdhTrStr__(&q);
        if (!k) break;
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
        if (*q != ':') {
            free(k);
            break;
        }
        q++;
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
        wchar_t *v = jdhTrStr__(&q);
        if (!v) {
            free(k);
            break;
        }
        wchar_t **nk = (wchar_t **)realloc(t->k, sizeof(wchar_t *) * (t->n + 1)),
                **nv = (wchar_t **)realloc(t->v, sizeof(wchar_t *) * (t->n + 1));
        if (nk) t->k = nk;
        if (nv) t->v = nv;
        if (!nk || !nv) {
            free(k);
            free(v);
            break;
        }
        t->k[t->n] = k;
        t->v[t->n] = v;
        t->n++;
    }
    free(b);
}

static inline const wchar_t *jdhTrSelf__(const wchar_t *key) {
    static JdhTrTab__ tab[3];
    static int ready;
    if (!ready) {
        ready = 1;
        wchar_t dir[MAX_PATH] = L"", lc[8] = L"ko";
        HMODULE me = NULL;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCWSTR)(void *)&jdhTrSelf__, &me) &&
            GetModuleFileNameW(me, dir, MAX_PATH)) {
            wchar_t *s = wcsrchr(dir, L'\\');
            if (s) *s = 0;
        }
        wchar_t cf[MAX_PATH];
        DWORD an = GetEnvironmentVariableW(L"APPDATA", cf, MAX_PATH);
        if (an && an < MAX_PATH - 40) {
            wcscat(cf, L"\\JDH\\dev-settings.txt");
            HANDLE f = CreateFileW(cf, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
            if (f != INVALID_HANDLE_VALUE) {
                char b[8192];
                DWORD n = 0;
                ReadFile(f, b, sizeof b - 1, &n, NULL);
                CloseHandle(f);
                b[n] = 0;
                for (char *p = b; (p = strstr(p, "lang=")); p += 5)
                    if (p == b || p[-1] == '\n') {
                        int i = 0;
                        p += 5;
                        while (i < 7 && p[i] && p[i] != '\r' && p[i] != '\n') {
                            lc[i] = (wchar_t)p[i];
                            i++;
                        }
                        lc[i] = 0;
                        break;
                    }
            }
        }
        const wchar_t *order[3] = {lc, L"en", L"ko"};
        for (int i = 0; i < 3 && dir[0]; i++) {
            wchar_t fp[MAX_PATH];
            _snwprintf(fp, MAX_PATH, L"%ls\\lang\\%ls.json", dir, order[i]);
            fp[MAX_PATH - 1] = 0;
            jdhTrLoad__(&tab[i], fp);
        }
    }
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < tab[i].n; j++)
            if (!wcscmp(tab[i].k[j], key)) return tab[i].v[j];
    return NULL;
}

/* 언어 파일의 글 (그 키가 어느 언어 파일에도 없으면 def) — 예: jdhTr(h, L"styler", L"S_TITLE", L"Styler")
 *   Dev. 0.9.5 이상 = Dev. 가 찾아 줌 · 그 아래 = 플러그인이 제 lang 폴더를 직접 읽음 */
static inline const wchar_t *jdhTr(const JdhHost *h, const wchar_t *id, const wchar_t *key, const wchar_t *def) {
    if (!JDH_HAS_LANG(h) || !h->tr) {
        const wchar_t *t = jdhTrSelf__(key);
        return t ? t : def;
    }
    const wchar_t *t = h->tr(id, key);
    return t && wcscmp(t, key) ? t : def;
}
#else /* 리눅스 Dev. 는 늘 tr 이 있음 (예전 Dev. 가 없음) */
static inline const wchar_t *jdhTr(const JdhHost *h, const wchar_t *id, const wchar_t *key, const wchar_t *def) {
    if (!JDH_HAS_LANG(h) || !h->tr) return def;
    const wchar_t *t = h->tr(id, key);
    return t && wcscmp(t, key) ? t : def;
}
#endif
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h);
JDH_PLUGIN void jdh_plugin_stop(void);
/* 위계: plugin.json 의 "parent": "부모 id" — 부모가 켜져 있고 먼저 불러와져야 자식을 불러옴 (부모 init 이 0 이면
 *   자식도 안 불러옴)
 *   「중요 설정」 에서 자식을 켜면 부모도 켜지고 · 부모를 끄면 자식도 꺼짐 · 목록은 부모 밑에 ㄴ 로 · 자식은
 *     h->plugin(L"부모 id") 로 부모의 함수를 부름 */

#ifdef __cplusplus
}
#endif
#endif
