/* jdh_plugin.h — JawBreaker Dev. 플러그인 (0.9.2 · C 로 만든 DLL · Windows)
 *
 *   플러그인 = %APPDATA%\JDH\plugins\<이름>.dll — Dev. 의 설정 창 「중요 설정」 에서 켜면 다음에 열 때부터 불러옵니다.
 *   격리가 없습니다: 플러그인은 Dev. 와 같은 프로세스 · 같은 권한으로 돕니다 (창 핸들을 받아 에디터 자체를 고칠 수도 있음).
 *   잘못된 플러그인 때문에 Dev. 가 열리지 않으면 Shift 를 누른 채 열거나 jbdev.exe --no-plugins 로 엽니다 (플러그인을 불러오지 않음).
 *
 *   만들기:  jdh plugin new 이름        → 이름/이름.c (이 헤더를 씀)
 *            jdh plugin build 이름      → 이름/이름.dll (zig · x86_64-windows-gnu)
 *            jdh plugin install 이름/이름.dll   → %APPDATA%\JDH\plugins 에 복사 (켜기는 설정 창에서)
 *
 *   플러그인이 내보내는 함수:
 *     JDH_PLUGIN int  jdh_plugin_init(const JdhHost *h);   반드시 · 0 을 돌려주면 불러오지 않음 (h 는 Dev. 가 끝날 때까지 유효)
 *     JDH_PLUGIN void jdh_plugin_stop(void);               있으면 · Dev. 가 닫힐 때
 *
 *   글자는 모두 UTF-16 (wchar_t) · Dev. 가 돌려준 문자열 중 text() 의 것만 h->free 로 풉니다 · 나머지는 Dev. 의 것 (다음 부름까지 유효).
 *   모든 함수는 Dev. 의 UI 스레드에서만 부릅니다 (명령 · 사건 · 창 메시지 안에서).
 */
#ifndef JDH_PLUGIN_H
#define JDH_PLUGIN_H
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif

#define JDH_PLUGIN_API 1
#define JDH_PLUGIN __declspec(dllexport)

/* 사건 (on 으로 받음) — arg 는 그 파일 · 프로젝트 경로 (없으면 L"") */
enum { JDH_EV_PROJECT = 1,   /* 프로젝트를 엶 (arg = 폴더) */
       JDH_EV_OPEN,          /* 파일을 탭으로 엶 (arg = 경로) */
       JDH_EV_SAVE,          /* 파일을 저장함 (arg = 경로) */
       JDH_EV_RUN,           /* ▶ 실행을 시작함 (arg = 프로젝트) */
       JDH_EV_RUNEND,        /* 실행이 끝남 (arg = 종료 코드 글자) */
       JDH_EV_THEME,         /* 테마를 바꿈 (arg = L"0" 기본 · L"1" 다크 · L"2" 라이트) */
       JDH_EV_CLOSE };       /* Dev. 를 닫음 */
/* 색 (color 로 받음 · COLORREF) */
enum { JDH_C_BG, JDH_C_PANEL, JDH_C_TEXT, JDH_C_DIM, JDH_C_ACCENT, JDH_C_LINE };

typedef void (*JdhCmdFn)(void *ud);
typedef void (*JdhEvFn)(int ev, const wchar_t *arg, void *ud);

typedef struct JdhHost {
    int api;                       /* JDH_PLUGIN_API */
    const wchar_t *version;        /* Dev. 버전 (예: L"0.9.2") */
    /* 에디터 자체 — 창 핸들 (서브클래싱 · 메시지 · 그리기로 무엇이든 고칠 수 있음 · 책임은 플러그인에) */
    HWND main, edit, logView, tree;   /* 주 창 · 코드 칸 (RichEdit) · 로그 칸 (RichEdit) · 프로젝트 트리 (TreeView) */
    /* 로그 · 상태 줄 */
    void (*log)(const wchar_t *text);          /* 디버그 로그 칸에 한 줄 */
    void (*status)(const wchar_t *text);       /* 아래 경로 줄 오른쪽 알림 */
    /* ☰ 메뉴 · 단축키 명령 — keys = L"Ctrl+Shift+K" · L"Alt+F9" · L"F12" (NULL = 단축키 없음) · 돌려준 값 = 명령 번호 (0 = 실패) */
    int (*command)(const wchar_t *menu, const wchar_t *keys, JdhCmdFn fn, void *ud);
    /* 편집 중인 글 (지금 탭) — 위치는 글자 단위 (줄바꿈 = 한 글자) */
    wchar_t *(*text)(void);                    /* 전체 글 (h->free 로 풂 · 탭이 없으면 NULL) */
    void (*setText)(const wchar_t *t);         /* 전체 바꿈 (되돌리기 한 번) */
    void (*selection)(int *start, int *end);   /* 선택 영역 (커서면 start == end) */
    void (*select)(int start, int end);
    void (*replace)(const wchar_t *t);         /* 선택 영역을 바꿈 (커서면 끼워 넣음) */
    const wchar_t *(*file)(void);              /* 지금 탭의 파일 경로 (L"" = 없음) */
    const wchar_t *(*project)(void);           /* 연 프로젝트 폴더 (L"" = 없음) */
    int (*open)(const wchar_t *path);          /* 파일을 탭으로 엶 (1 = 됨) */
    /* 자동완성 · 내장 설명서 */
    void (*complete)(const wchar_t *lib, const wchar_t *label, const wchar_t *detail, const wchar_t *insert, const wchar_t *doc);
                                               /* lib = Use 의 라이브러리 이름 (별칭. 뒤에 나옴 · L"jawbreaker" = 늘) · insert 의 $0 = 커서 자리 */
    void (*doc)(const wchar_t *title, const wchar_t *text);   /* 탐색기 맨 아래 「내장 설명서」 에 읽기 전용 쪽 (title.jbl) */
    /* 도구 창 — 왼쪽 도구 창 줄에 아이콘 (icon = 글자 하나 · 그림 문자) · 누르면 프로젝트 창 자리에 그 창 · 돌려준 HWND 안에 자식 창을 만들어 씀 */
    HWND (*panel)(const wchar_t *title, const wchar_t *icon);   /* 그 창의 단추 · 칸 알림 (WM_COMMAND) 을 받으려면 플러그인이 이 창을 서브클래싱 (SetWindowLongPtrW GWLP_WNDPROC) */
    /* 사건 */
    void (*on)(JdhEvFn fn, void *ud);
    void (*free)(void *p);
    unsigned long (*color)(int which);         /* JDH_C_* — 지금 테마의 색 */
} JdhHost;

#ifdef __cplusplus
}
#endif
#endif
