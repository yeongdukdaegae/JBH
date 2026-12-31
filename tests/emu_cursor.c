#include <windows.h>
#include <stdio.h>
/* 끼운 게임 위에서 커서가 보이는지 (Windows): emu_cursor.exe <게임 exe> <숨김 0|1> [프로젝트 폴더]
 *   부모 창을 만들고 게임을 끼움 → 글자를 칠 때처럼 부모가 커서를 숨김 → 마우스를 게임 위로 → 다시 보여야 0 으로 끝남 */
static LRESULT CALLBACK P(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }
static void pump(int ms) { DWORD t = GetTickCount(); MSG m; while (GetTickCount() - t < (DWORD)ms) { while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(5); } }
static int over;
static int rep(const char *w) { CURSORINFO c = {sizeof c}; GetCursorInfo(&c); HWND u = WindowFromPoint(c.ptScreenPos); wchar_t n[64] = L""; GetClassNameW(u, n, 64); printf("%s: flags %lu cursor %s at %ld,%ld over %ls\n", w, c.flags, c.hCursor ? "yes" : "NULL", c.ptScreenPos.x, c.ptScreenPos.y, n); fflush(stdout); over = !wcscmp(n, L"SDL_app"); return (c.flags & 1) && c.hCursor; }
int main(int ac, char **av) {
    WNDCLASSW c = {0}; c.lpfnWndProc = P; c.hInstance = GetModuleHandleW(0); c.lpszClassName = L"Par"; c.hCursor = LoadCursor(0, IDC_ARROW); RegisterClassW(&c);
    HWND top = CreateWindowW(L"Par", L"Dev", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 20, 20, 900, 600, 0, 0, c.hInstance, 0), sub = CreateWindowW(L"Par", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 300, 0, 560, 540, top, 0, c.hInstance, 0);
    char b[32]; sprintf(b, "%llu", (unsigned long long)(ULONG_PTR)sub); SetEnvironmentVariableA("JDH_RUN_EMBED", b);
    SetCursorPos(100, 200); pump(300); STARTUPINFOA si = {sizeof si}; PROCESS_INFORMATION pi; char cmd[600]; sprintf(cmd, ac > 3 ? "\"%s\" --no-box %s" : "\"%s\"", av[1], ac > 3 ? av[3] : "");
    if (!CreateProcessA(0, cmd, 0, 0, 0, 0, 0, 0, &si, &pi)) { printf("start fail %lu\n", GetLastError()); return 1; }
    pump(6000); rep("before typing"); if (atoi(av[2])) { printf("count after hide %d\n", ShowCursor(FALSE)); rep("typing"); }
    for (int i = 0; i < 12; i++) { SetCursorPos(450 + i * 10, 300 + i * 5); mouse_event(MOUSEEVENTF_MOVE, 1, 1, 0, 0); pump(80); } int ok = rep("over game"), on = over;
    SetCursorPos(100, 200); pump(500); if (atoi(av[2])) printf("count after restore %d\n", ShowCursor(TRUE)); rep("back"); TerminateProcess(pi.hProcess, 0);
    puts(!on ? "NOT-EMBEDDED" : ok ? "CURSOR-OK" : "CURSOR-HIDDEN"); return on ? !ok : 2; }
