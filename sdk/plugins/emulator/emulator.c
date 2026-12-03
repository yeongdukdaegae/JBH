/* Emulator — JawBreaker Dev. 공식 플러그인 (표준 API = API II · 0.9.3a)
 *   도구 막대 「셸 열기」 왼쪽의 ▣ 단추 · ☰ · Ctrl+Shift+E 로 엶 · 「매크로 생성」 단추 (기능은 다음에)
 *   탭 줄에 늘 「초기 실행 예시」 탭 (프로젝트를 열면 맨 앞에 생김 · 닫아도 ☰ 「초기 실행 예시 (Emulator)」 · Ctrl+Shift+E 로 다시)
 *   = 그 프로젝트를 창을 숨긴 채 실행해 시작 직후의 화면을 찍어 보여 줌 (jdh run … --shot --hide · 실행 파일은 <이름>-preview.exe 라 ▶ 실행과 안 부딪침)
 *   DisPlayer 나 obJector 가 필요 (화면을 여는 프로젝트만 · dis.setDisplay(); 등) · 저장할 때마다 다시 찍음 · 「다시 찍기」 단추
 *   컴파일러는 건드리지 않음 — 설치된 jdh 를 그대로 부름 (API II 규칙)
 *   만들기: jdh plugin build sdk/plugins/emulator → jdh plugin pack sdk/plugins/emulator
 */
#include "jdh_plugin.h"
#include <wchar.h>
#include <stdio.h>

#define WM_EMU_DONE (WM_APP + 71)
#define ID_EMU_AGAIN 7101
#define ID_EMU_MACRO 7102
static const JdhHost *H;
static HWND VIEW, BTN, BMAC;
static WNDPROC OLDPROC;
static HBITMAP SHOT; static int SW, SH;
static wchar_t MSGT[2048];          /* 그림 대신 보일 글 (없으면 "") */
static wchar_t WHEN[64];            /* 찍은 시각 */
static volatile LONG BUSY, AGAIN;   /* 찍는 중 · 끝나면 한 번 더 */
static wchar_t BMP[MAX_PATH];
static HFONT FONT, FONTB;

typedef struct { wchar_t proj[MAX_PATH]; int w, h; } Job;

/* ---- 프로젝트에 DisPlayer · obJector 가 있는지 (.jb · .jbl · build 등은 뺌 · 깊이 4) ---- */
static int hasWord(const char *b, const char *w) { return strstr(b, w) != NULL; }
static int scanDir(const wchar_t *dir, int depth) {
    if (depth > 4) return 0;
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f); if (h == INVALID_HANDLE_VALUE) return 0;
    int found = 0;
    do {
        const wchar_t *n = f.cFileName; if (n[0] == L'.') continue;
        wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\%ls", dir, n); p[MAX_PATH - 1] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!_wcsicmp(n, L"build") || !_wcsicmp(n, L"ext") || !_wcsicmp(n, L"node_modules") || !_wcsicmp(n, L"__pycache__") || wcsstr(n, L"_data")) continue;
            found = scanDir(p, depth + 1);
        } else {
            size_t L = wcslen(n); int jb = (L > 3 && !_wcsicmp(n + L - 3, L".jb")) || (L > 4 && !_wcsicmp(n + L - 4, L".jbl"));
            if (!jb || f.nFileSizeLow > 4 * 1024 * 1024) continue;
            HANDLE fh = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); if (fh == INVALID_HANDLE_VALUE) continue;
            DWORD sz = GetFileSize(fh, NULL), rd = 0; char *b = HeapAlloc(GetProcessHeap(), 0, sz + 1);
            if (b && ReadFile(fh, b, sz, &rd, NULL)) { b[rd] = 0; found = hasWord(b, "Use DisPlayer") || hasWord(b, "Use obJector"); }
            if (b) HeapFree(GetProcessHeap(), 0, b); CloseHandle(fh);
        }
    } while (!found && FindNextFileW(h, &f));
    FindClose(h); return found;
}

/* ---- 찍기 (뒤 스레드) ---- */
static void setMsg(const wchar_t *t) { wcsncpy(MSGT, t, 2047); MSGT[2047] = 0; }
static DWORD WINAPI shotThread(LPVOID arg) {
    Job *j = (Job *)arg; wchar_t jdh[MAX_PATH], cmd[MAX_PATH * 4];
    GetModuleFileNameW(NULL, jdh, MAX_PATH); wchar_t *sl = wcsrchr(jdh, L'\\'); if (sl) *sl = 0; wcscat(jdh, L"\\jdh.exe");
    DeleteFileW(BMP);
    _snwprintf(cmd, MAX_PATH * 4, L"\"%ls\" run \"%ls\" --shot \"%ls\" --shot-at 1500 --size %dx%d --hide --mute", jdh, j->proj, BMP, j->w, j->h); cmd[MAX_PATH * 4 - 1] = 0;
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE}; HANDLE rd = NULL, wr = NULL;
    CreatePipe(&rd, &wr, &sa, 0); SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si; PROCESS_INFORMATION pi; ZeroMemory(&si, sizeof si); si.cb = sizeof si; ZeroMemory(&pi, sizeof pi);
    si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = NULL;
    HANDLE job = CreateJobObjectW(NULL, NULL);   /* jdh 가 띄운 게임까지 한꺼번에 끝냄 */
    { JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; ZeroMemory(&li, sizeof li); li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li); }
    char *out = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 65536); DWORD on = 0;
    int ok = 0, timedOut = 0, started = 0; DWORD code = 1;
    if (CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, j->proj, &si, &pi)) {
        started = 1; AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); CloseHandle(wr); wr = NULL;
        DWORD t0 = GetTickCount();
        for (;;) {   /* 출력 모으기 (처음 한 번은 실행기 빌드로 오래 걸림 · 최대 3분) */
            DWORD avail = 0;
            while (PeekNamedPipe(rd, NULL, 0, NULL, &avail, NULL) && avail) { DWORD n = 0; char tmp[4096]; if (!ReadFile(rd, tmp, avail < sizeof tmp ? avail : sizeof tmp, &n, NULL) || !n) break; if (on + n < 65535) { memcpy(out + on, tmp, n); on += n; } else { memmove(out, out + n, on - n); memcpy(out + on - n, tmp, n); } }
            if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) { DWORD n = 0; char tmp[4096]; while (PeekNamedPipe(rd, NULL, 0, NULL, &avail, NULL) && avail && ReadFile(rd, tmp, avail < sizeof tmp ? avail : sizeof tmp, &n, NULL) && n && on + n < 65535) { memcpy(out + on, tmp, n); on += n; } break; }
            if (GetTickCount() - t0 > 180000) { timedOut = 1; TerminateJobObject(job, 1); break; }
        }
        GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        ok = GetFileAttributesW(BMP) != INVALID_FILE_ATTRIBUTES;
    }
    if (wr) CloseHandle(wr); CloseHandle(rd); CloseHandle(job);
    if (!ok) {   /* 오류 줄 (✖ …) 만 골라 보여 줌 */
        out[on] = 0; wchar_t *w = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (on + 1) * sizeof(wchar_t)); MultiByteToWideChar(CP_UTF8, 0, out, -1, w, (int)on + 1);
        wchar_t m[2048]; m[0] = 0;
        if (timedOut) wcscpy(m, L"시간이 다 되었습니다 (3분) — 화면을 열지 않는 프로젝트일 수 있습니다.\r\n");
        for (wchar_t *ln = w, *nx; ln && *ln; ln = nx) { nx = wcschr(ln, L'\n'); if (nx) *nx++ = 0; if (wcsstr(ln, L"✖") && wcslen(m) + wcslen(ln) < 1900) { wcscat(m, ln); wcscat(m, L"\r\n"); } }
        if (!started) _snwprintf(m, 2048, L"jdh.exe 를 실행하지 못했습니다: %ls", jdh);
        if (!m[0]) _snwprintf(m, 2048, L"화면을 찍지 못했습니다 (종료 코드 %lu) — dis.setDisplay(); 처럼 화면을 여는지 확인하십시오.", code);
        setMsg(m); HeapFree(GetProcessHeap(), 0, w);
    }
    HeapFree(GetProcessHeap(), 0, out); HeapFree(GetProcessHeap(), 0, j);
    PostMessageW(VIEW, WM_EMU_DONE, ok, 0);
    return 0;
}
static void capture(void) {
    if (!VIEW) return;
    const wchar_t *pj = H->project(); if (!pj || !*pj) { setMsg(L"프로젝트가 열려 있지 않습니다."); InvalidateRect(VIEW, NULL, TRUE); return; }
    if (InterlockedCompareExchange(&BUSY, 1, 0)) { AGAIN = 1; return; }   /* 찍는 중이면 끝난 뒤 한 번 더 */
    if (!scanDir(pj, 0)) { BUSY = 0; setMsg(L"초기 실행 예시에는 DisPlayer 나 obJector 가 필요합니다.\r\n(Use DisPlayer call dis; · Use obJector call oje; 를 쓰고 화면을 여는 프로젝트만 미리 볼 수 있습니다)"); if (SHOT) { DeleteObject(SHOT); SHOT = NULL; } InvalidateRect(VIEW, NULL, TRUE); return; }
    RECT r; GetClientRect(VIEW, &r); int w = r.right - 24, h = r.bottom - 64; if (w < 160) w = 160; if (h < 120) h = 120;
    Job *j = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *j); wcsncpy(j->proj, pj, MAX_PATH - 1); j->w = w; j->h = h;
    setMsg(L"찍는 중… (처음 한 번은 실행기를 빌드하느라 오래 걸립니다)"); InvalidateRect(VIEW, NULL, TRUE); EnableWindow(BTN, FALSE);
    HANDLE t = CreateThread(NULL, 0, shotThread, j, 0, NULL); if (t) CloseHandle(t); else { BUSY = 0; HeapFree(GetProcessHeap(), 0, j); }
}

/* ---- 창 ---- */
static void paint(HWND h, HDC dc) {
    RECT r; GetClientRect(h, &r);
    HBRUSH bg = CreateSolidBrush(H->color(JDH_C_BG)); FillRect(dc, &r, bg); DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, FONTB); SetTextColor(dc, H->color(JDH_C_TEXT));
    RECT tr = {12, 12, r.right - 260, 40}; DrawTextW(dc, L"초기 실행 예시", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, FONT); SetTextColor(dc, H->color(JDH_C_DIM));
    RECT wr = {140, 12, r.right - 260, 40}; DrawTextW(dc, WHEN, -1, &wr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT area = {12, 52, r.right - 12, r.bottom - 12};
    if (SHOT && !MSGT[0]) {
        int aw = area.right - area.left, ah = area.bottom - area.top; double k = (double)aw / SW; if ((double)ah / SH < k) k = (double)ah / SH; if (k > 1) k = 1;
        int dw = (int)(SW * k), dh = (int)(SH * k), x = area.left + (aw - dw) / 2, y = area.top + (ah - dh) / 2;
        HDC m = CreateCompatibleDC(dc); HGDIOBJ ob = SelectObject(m, SHOT); SetStretchBltMode(dc, HALFTONE); SetBrushOrgEx(dc, 0, 0, NULL);
        StretchBlt(dc, x, y, dw, dh, m, 0, 0, SW, SH, SRCCOPY); SelectObject(m, ob); DeleteDC(m);
        HPEN pn = CreatePen(PS_SOLID, 1, H->color(JDH_C_LINE)); HGDIOBJ op = SelectObject(dc, pn), obr = SelectObject(dc, GetStockObject(NULL_BRUSH)); Rectangle(dc, x - 1, y - 1, x + dw + 1, y + dh + 1); SelectObject(dc, op); SelectObject(dc, obr); DeleteObject(pn);
    } else {
        SetTextColor(dc, wcsstr(MSGT, L"✖") ? H->color(JDH_C_ERROR) : H->color(JDH_C_DIM));
        DrawTextW(dc, MSGT[0] ? MSGT : L"「다시 찍기」 를 누르십시오.", -1, &area, DT_LEFT | DT_WORDBREAK);
    }
    SelectObject(dc, of);
}
static LRESULT CALLBACK ViewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC wdc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HDC dc = CreateCompatibleDC(wdc); HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom); HGDIOBJ ob = SelectObject(dc, bm);
        paint(h, dc); BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: if (BTN) MoveWindow(BTN, LOWORD(lp) - 124, 10, 112, 30, TRUE); if (BMAC) MoveWindow(BMAC, LOWORD(lp) - 244, 10, 112, 30, TRUE); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_COMMAND: if (LOWORD(wp) == ID_EMU_AGAIN) { capture(); return 0; }
        if (LOWORD(wp) == ID_EMU_MACRO) { H->status(L"매크로 생성은 아직 준비 중입니다"); return 0; }   /* 기능은 다음에 (사용자가 정함) */
        break;
    case WM_EMU_DONE: {
        if (wp) { HBITMAP b = (HBITMAP)LoadImageW(NULL, BMP, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION);
            if (b) { if (SHOT) DeleteObject(SHOT); SHOT = b; BITMAP bi; GetObjectW(b, sizeof bi, &bi); SW = bi.bmWidth; SH = bi.bmHeight; MSGT[0] = 0;
                SYSTEMTIME st; GetLocalTime(&st); _snwprintf(WHEN, 64, L"%02d:%02d:%02d 에 찍음 · 시작 1.5초 뒤", st.wHour, st.wMinute, st.wSecond); }
            else setMsg(L"찍은 그림을 읽지 못했습니다."); }
        BUSY = 0; EnableWindow(BTN, TRUE); InvalidateRect(h, NULL, FALSE);
        if (AGAIN) { AGAIN = 0; capture(); }
        return 0; }
    }
    return CallWindowProcW(OLDPROC, h, msg, wp, lp);
}
static void openTab(void *ud) { (void)ud; H->tabOpen(VIEW, 1); if (!SHOT && !BUSY) capture(); }
static void onEvent(int ev, const wchar_t *arg, void *ud) {
    (void)ud; (void)arg;
    if (ev == JDH_EV_PROJECT) { if (SHOT) { DeleteObject(SHOT); SHOT = NULL; } WHEN[0] = 0; H->tabOpen(VIEW, 0); capture(); }   /* 늘 있는 탭 */
    else if (ev == JDH_EV_SAVE) capture();
    else if (ev == JDH_EV_THEME) InvalidateRect(VIEW, NULL, FALSE);
}
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (h->api < 2) return 0;   /* 표준 API = API II */
    H = h;
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp); _snwprintf(BMP, MAX_PATH, L"%lsjdh-emulator-%lu.bmp", tmp, GetCurrentProcessId()); BMP[MAX_PATH - 1] = 0;
    FONT = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FONTB = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    VIEW = h->tabView(L"초기 실행 예시"); if (!VIEW) return 0;
    OLDPROC = (WNDPROC)SetWindowLongPtrW(VIEW, GWLP_WNDPROC, (LONG_PTR)ViewProc);
    BTN = CreateWindowExW(0, L"BUTTON", L"다시 찍기", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 10, 112, 30, VIEW, (HMENU)(INT_PTR)ID_EMU_AGAIN, NULL, NULL);
    SendMessageW(BTN, WM_SETFONT, (WPARAM)FONT, TRUE);
    BMAC = CreateWindowExW(0, L"BUTTON", L"매크로 생성", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 10, 112, 30, VIEW, (HMENU)(INT_PTR)ID_EMU_MACRO, NULL, NULL);
    SendMessageW(BMAC, WM_SETFONT, (WPARAM)FONT, TRUE);
    { RECT r; GetClientRect(VIEW, &r); MoveWindow(BTN, r.right - 124, 10, 112, 30, TRUE); MoveWindow(BMAC, r.right - 244, 10, 112, 30, TRUE); }   /* 창은 이미 크기가 정해져 있음 (WM_SIZE 가 다시 오지 않을 수 있음) */
    h->command(L"초기 실행 예시 (Emulator)", L"Ctrl+Shift+E", openTab, NULL);
    h->button(L"▣", L"에뮬레이터 (초기 실행 예시)", openTab, NULL);   /* 도구 막대 「셸 열기」 왼쪽 */
    h->on(onEvent, NULL);
    if (h->project()[0]) { h->tabOpen(VIEW, 0); capture(); }   /* 이미 프로젝트가 열려 있으면 */
    h->log(L"[Emulator] 초기 실행 예시 탭을 켰습니다");
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) { if (SHOT) DeleteObject(SHOT); DeleteFileW(BMP); }
