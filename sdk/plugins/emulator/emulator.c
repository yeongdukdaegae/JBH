/* Emulator — JawBreaker Dev. 공식 플러그인 (표준 API = API II · 0.9.3)
 *   도구 막대 「셸 열기」 왼쪽의 ▣ 단추 · ☰ · Ctrl+Shift+E 로 엶 · 탭 줄에 늘 「초기 실행 예시」 탭 (프로젝트를 열면 맨 앞에)
 *   ① 실행 전: 그 프로젝트를 창을 숨긴 채 실행해 시작 직후의 화면을 찍어 보여 줌 (jdh run … --shot --hide · <이름>-preview.exe)
 *      DisPlayer 나 obJector 가 필요 (화면을 여는 프로젝트만 · dis.setDisplay(); 등) · 저장할 때마다 다시 찍음 · 「다시 찍기」
 *   ② ▶ 실행 (🐞 도) = 게임 창이 이 탭 안에 끼워져 돎 (runEnv → 실행기의 JDH_RUN_EMBED · runtime/src/emu.c)
 *      「일시 정지」 · Alt+Space = 게임 시계째 멈춤 / 계속 (문장 · 물리 · 움직임 · 소리)
 *      「배속」 = 재생 배속 0.25× ~ 8× (게임 시계의 빠르기 · 움직임 · 물리 · wait · 타이머 · 소리는 그대로 · 지점까지 재생도 이 빠르기로)
 *   ③ 「지점 저장」 = 이 실행의 처음부터 지금까지의 입력 + 처음 파일 상태 + 난수 씨 (게임 시각까지) · 9개까지
 *      「지점 불러오기」 = 처음 파일 상태에서 같은 입력을 같은 시각에 다시 넣어 그 지점까지 간 뒤 멈춤 (실제 시간만큼 걸림 · 그동안 입력은 막힘)
 *      그 뒤의 저장 (Store · genJson · overWriteFile) 은 그 지점의 폴더에만 (points\N\work) · 진짜 데이터는 그대로
 *      ※ 실제 시각 (jaw.now…) · 네트워크 · 스레드 차례에 따라 달라지는 게임은 똑같이 되지 않을 수 있음
 *   ④ 「매크로 생성」 = 창 하나: 매크로 5개 (프로젝트 폴더 밖 %APPDATA%\JDH\emulator\<일련번호>\macros · 일련번호 = project.jbs 의 id)
 *      줄 코드 (JB 형식 key("space"); · 파이썬 형식 key("space") 둘 다) · 입력 명령만 (key · keyDown · keyUp · click · mouseDown · mouseUp · move · wheel · text · wait · repeat)
 *      「녹화」 = 실행 중 한 입력을 「녹화 끝」 까지 줄 코드로 · 누르면 실행 · 다시 누르면 중지
 *   ⑤ 화면 해상도 (0.9.5a · 사용자: 「설정 기능 탭 단추로 가로 · 세로」) = Dev. 설정 「기능」 탭의 「Emulator 화면」 단추 (host->setting)
 *      가로 × 세로 픽셀 = 탭에 끼워 도는 게임 화면의 크기 (가운데 · 탭보다 크면 잘림) · 0 = 탭에 맞춤 · %APPDATA%\JDH\emulator\screen.txt
 *   컴파일러는 건드리지 않음 — 설치된 jdh 를 그대로 부름 (API II 규칙 · runEnv 는 JDH_RUN_* 만)
 *   만들기: jdh plugin build sdk/plugins/emulator → jdh plugin pack sdk/plugins/emulator
 */
#include "jdh_plugin.h"
#include <wchar.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

#define WM_EMU_DONE (WM_APP + 71)
enum { ID_EMU_AGAIN = 7101, ID_EMU_MACRO, ID_EMU_SAVEPT, ID_EMU_LOADPT, ID_EMU_PAUSE, ID_EMU_SPEED, ID_SPD_FIRST = 7150, ID_PT_FIRST = 7200, ID_PT_DEL = 7220, ID_PT_DELALL = 7240 };
#define NBTN 6
#define MAXPT 9
static const JdhHost *H;
static const wchar_t *T(const wchar_t *key) { return jdhTr(H, L"emulator", key, key); }   /* 보이는 글 = lang\<언어>.json (0.9.5) */
static HWND VIEW, SCREEN, BT[NBTN];
static WNDPROC OLDPROC;
static HBITMAP SHOT; static int SW, SH;
static wchar_t MSGT[2048];          /* 그림 대신 보일 글 (없으면 "") */
static wchar_t WHEN[96];            /* 찍은 시각 · 실행 상태 */
static volatile LONG BUSY, AGAIN;   /* 찍는 중 · 끝나면 한 번 더 */
static wchar_t BMP[MAX_PATH];
static HFONT FONT, FONTB;
static wchar_t ROOT[MAX_PATH];      /* %APPDATA%\JDH\emulator\<id> */
static int SPEED = 100;            /* 재생 배속 × 100 (사용자: 「재생 배속 조절」) — 다음 실행에도 그대로 */
static int RUNNING, LOADPT;         /* 실행 중 · 다음 실행 = 지점 N 불러오기 */
static int RESW, RESH;              /* 게임 화면 해상도 (0 = 탭에 맞춤 · 0.9.5a) */

/* ---- 제어 파일 (runtime/src/emu.c 의 EmuCtl 과 같은 배치) ---- */
typedef struct { int magic; volatile int pause, paused, macroSeq, macroStop, macroRun; volatile double vt; volatile int replaying, pid, frames, speed; char macro[8192]; } EmuCtl;   /* speed = 배속 × 100 */
static EmuCtl *CT; static wchar_t CTLF[MAX_PATH];
static void ctlMap(void) {
    if (CT) return;
    HANDLE f = CreateFileW(CTLF, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) return;
    HANDLE m = CreateFileMappingW(f, NULL, PAGE_READWRITE, 0, sizeof(EmuCtl), NULL); CloseHandle(f); if (!m) return;
    CT = (EmuCtl *)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(EmuCtl)); CloseHandle(m);
}

/* ---- 파일 도움 ---- */
static char *readA(const wchar_t *p, DWORD *n) {
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return NULL;
    DWORD sz = GetFileSize(f, NULL), rd = 0; char *b = malloc(sz + 1); if (b && ReadFile(f, b, sz, &rd, NULL)) b[rd] = 0; else { free(b); b = NULL; }
    CloseHandle(f); if (n) *n = rd; return b;
}
static int writeA(const wchar_t *p, const char *b, DWORD n) {
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD w = 0; BOOL ok = WriteFile(f, b, n, &w, NULL); CloseHandle(f); return ok && w == n;
}
static void mkdirs(const wchar_t *p) { wchar_t t[MAX_PATH]; wcsncpy(t, p, MAX_PATH - 1); t[MAX_PATH - 1] = 0; for (wchar_t *q = t + 3; *q; q++) if (*q == L'\\') { *q = 0; CreateDirectoryW(t, NULL); *q = L'\\'; } CreateDirectoryW(t, NULL); }
static void delTree(const wchar_t *dir) {
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f);
    if (h != INVALID_HANDLE_VALUE) { do { if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\%ls", dir, f.cFileName); p[MAX_PATH - 1] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) delTree(p); else { SetFileAttributesW(p, FILE_ATTRIBUTE_NORMAL); DeleteFileW(p); } } while (FindNextFileW(h, &f)); FindClose(h); }
    RemoveDirectoryW(dir);
}
static void copyTree(const wchar_t *src, const wchar_t *dst) {
    mkdirs(dst); wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", src); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f); if (h == INVALID_HANDLE_VALUE) return;
    do { if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        wchar_t a[MAX_PATH], b[MAX_PATH]; _snwprintf(a, MAX_PATH, L"%ls\\%ls", src, f.cFileName); _snwprintf(b, MAX_PATH, L"%ls\\%ls", dst, f.cFileName); a[MAX_PATH - 1] = b[MAX_PATH - 1] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) copyTree(a, b); else CopyFileW(a, b, FALSE);
    } while (FindNextFileW(h, &f));
    FindClose(h);
}
static int exists(const wchar_t *p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

/* ---- 프로젝트 일련번호 (project.jbs 의 id = 16자리 16진수 · 없으면 넣음) → ROOT ---- */
static int projRoot(void) {
    const wchar_t *pj = H->project(); if (!pj || !*pj) return 0;
    wchar_t jp[MAX_PATH]; _snwprintf(jp, MAX_PATH, L"%ls\\project.jbs", pj); jp[MAX_PATH - 1] = 0;
    DWORD n = 0; char *s = readA(jp, &n); if (!s) return 0;
    char id[40] = "";
    for (char *ln = s; ln && *ln; ) {
        char *e = strchr(ln, '\n'); char *a = ln; while (*a == ' ' || *a == '\t') a++;
        if (a[0] == 'i' && a[1] == 'd' && (a[2] == ' ' || a[2] == '\t' || a[2] == '=')) { char *v = strchr(a, '='); if (v) { v++; while (*v == ' ' || *v == '\t') v++; int k = 0; while (k < 32 && ((v[k] >= '0' && v[k] <= '9') || (v[k] >= 'a' && v[k] <= 'f') || (v[k] >= 'A' && v[k] <= 'F'))) { id[k] = v[k]; k++; } id[k] = 0; } }
        ln = e ? e + 1 : NULL;
    }
    if (!id[0]) {   /* 처음: 무작위 번호를 한 줄 덧붙임 (폴더를 옮겨도 같은 매크로 · 지점) */
        LARGE_INTEGER c; QueryPerformanceCounter(&c); unsigned long long x = (unsigned long long)c.QuadPart ^ ((unsigned long long)GetTickCount() << 32) ^ ((unsigned long long)GetCurrentProcessId() << 16);
        for (int i = 0; i < 4; i++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; x += (unsigned long long)rand() << (i * 8); }
        snprintf(id, sizeof id, "%016llx", x);
        size_t L = strlen(s); char *o = malloc(L + 64); memcpy(o, s, L); if (L && s[L - 1] != '\n') o[L++] = '\n';
        L += (size_t)sprintf(o + L, "id = %s\n", id); writeA(jp, o, (DWORD)L); free(o);
        H->log(T(L"ID_ADDED"));
    }
    free(s);
    wchar_t a[MAX_PATH]; DWORD k = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH); if (!k || k >= MAX_PATH - 80) return 0;
    _snwprintf(ROOT, MAX_PATH, L"%ls\\JDH\\emulator\\%hs", a, id); ROOT[MAX_PATH - 1] = 0; mkdirs(ROOT);
    return 1;
}
static void rp(wchar_t *o, const wchar_t *fmt, ...) { wchar_t t[MAX_PATH]; va_list ap; va_start(ap, fmt); _vsnwprintf(t, MAX_PATH, fmt, ap); va_end(ap); t[MAX_PATH - 1] = 0; _snwprintf(o, MAX_PATH, L"%ls\\%ls", ROOT, t); o[MAX_PATH - 1] = 0; }

/* ---- 프로젝트에 DisPlayer · obJector 가 있는지 (.jb · .jbl · build 등은 뺌 · 깊이 4) ---- */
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
            char *b = readA(p, NULL); if (b) { found = strstr(b, "Use DisPlayer") || strstr(b, "Use obJector"); free(b); }
        }
    } while (!found && FindNextFileW(h, &f));
    FindClose(h); return found;
}

/* ---- 찍기 (뒤 스레드) ---- */
typedef struct { wchar_t proj[MAX_PATH]; int w, h; } Job;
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
        ok = exists(BMP);
    }
    if (wr) CloseHandle(wr); CloseHandle(rd); CloseHandle(job);
    if (!ok) {   /* 오류 줄 (✖ …) 만 골라 보여 줌 */
        out[on] = 0; wchar_t *w = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (on + 1) * sizeof(wchar_t)); MultiByteToWideChar(CP_UTF8, 0, out, -1, w, (int)on + 1);
        wchar_t m[2048]; m[0] = 0;
        if (timedOut) wcscpy(m, T(L"TIMEOUT"));
        for (wchar_t *ln = w, *nx; ln && *ln; ln = nx) { nx = wcschr(ln, L'\n'); if (nx) *nx++ = 0; if (wcsstr(ln, L"✖") && wcslen(m) + wcslen(ln) < 1900) { wcscat(m, ln); wcscat(m, L"\r\n"); } }
        if (!started) _snwprintf(m, 2048, T(L"NO_JDH"), jdh);
        if (!m[0]) _snwprintf(m, 2048, T(L"SHOT_FAIL"), code);
        setMsg(m); HeapFree(GetProcessHeap(), 0, w);
    }
    HeapFree(GetProcessHeap(), 0, out); HeapFree(GetProcessHeap(), 0, j);
    PostMessageW(VIEW, WM_EMU_DONE, ok, 0);
    return 0;
}
static void capture(void) {
    if (!VIEW || RUNNING) return;
    const wchar_t *pj = H->project(); if (!pj || !*pj) { setMsg(T(L"NO_PROJECT")); InvalidateRect(VIEW, NULL, TRUE); return; }
    if (InterlockedCompareExchange(&BUSY, 1, 0)) { AGAIN = 1; return; }   /* 찍는 중이면 끝난 뒤 한 번 더 */
    if (!scanDir(pj, 0)) { BUSY = 0; setMsg(T(L"NEED_DIS")); if (SHOT) { DeleteObject(SHOT); SHOT = NULL; } InvalidateRect(VIEW, NULL, TRUE); return; }
    RECT r; GetClientRect(VIEW, &r); int w = r.right - 24, h = r.bottom - 64; if (w < 160) w = 160; if (h < 120) h = 120;
    Job *j = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *j); wcsncpy(j->proj, pj, MAX_PATH - 1); j->w = w; j->h = h;
    setMsg(T(L"SHOOTING")); InvalidateRect(VIEW, NULL, TRUE); EnableWindow(BT[0], FALSE);
    HANDLE t = CreateThread(NULL, 0, shotThread, j, 0, NULL); if (t) CloseHandle(t); else { BUSY = 0; HeapFree(GetProcessHeap(), 0, j); }
}

/* ---- 실행 · 일시 정지 · 지점 ---- */
static int live(void) { return RUNNING && CT && CT->magic == 0x4345424A; }
static void togglePause(void) {
    if (!live()) { H->status(T(L"NOT_RUNNING")); return; }
    CT->pause = !CT->pause; H->status(CT->pause ? T(L"ST_PAUSED") : T(L"ST_RESUMED"));
    wchar_t lg[120]; _snwprintf(lg, 120, T(L"LOG_PAUSE"), CT->pause ? T(L"PAUSE") : T(L"RESUME"), CT->vt / 1000); lg[119] = 0; H->log(lg);
}
static const int SPDS[] = { 25, 50, 100, 150, 200, 400, 800 };
static void spdLabel(void) { wchar_t t[32]; if (SPEED % 100 == 0) _snwprintf(t, 32, T(L"SPEED_D"), SPEED / 100); else _snwprintf(t, 32, T(L"SPEED_G"), SPEED / 100.0); if (BT[5]) SetWindowTextW(BT[5], t); }
static void setSpeed(int k) {
    SPEED = k; if (CT) CT->speed = k; spdLabel();
    wchar_t t[64]; _snwprintf(t, 64, T(L"SPEED_ST"), k / 100.0); H->status(t);
}
static void speedMenu(void) {   /* 「배속」 단추 → 고르기 */
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < (int)(sizeof SPDS / sizeof *SPDS); i++) { wchar_t t[32]; _snwprintf(t, 32, L"%g×%ls", SPDS[i] / 100.0, SPDS[i] == 100 ? T(L"NORMAL") : L""); AppendMenuW(m, MF_STRING | (SPDS[i] == SPEED ? MF_CHECKED : 0), ID_SPD_FIRST + i, t); }
    RECT r; GetWindowRect(BT[5], &r);
    int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, r.left, r.bottom, 0, VIEW, NULL); DestroyMenu(m);
    if (c >= ID_SPD_FIRST && c < ID_SPD_FIRST + (int)(sizeof SPDS / sizeof *SPDS)) setSpeed(SPDS[c - ID_SPD_FIRST]);
}
static void ptPath(wchar_t *o, int k, const wchar_t *rest) { rp(o, L"points\\%d%ls%ls", k, rest[0] ? L"\\" : L"", rest); }
static int ptInfo(int k, double *at, wchar_t *when, int wn) {   /* 0 = 없음 */
    wchar_t p[MAX_PATH]; ptPath(p, k, L"at.txt"); char *s = readA(p, NULL); if (!s) return 0;
    if (at) *at = atof(s);
    if (when) { char *t = strchr(s, '\n'); when[0] = 0; if (t) { t++; char *e = strchr(t, '\n'); if (e) *e = 0; MultiByteToWideChar(CP_UTF8, 0, t, -1, when, wn); when[wn - 1] = 0; } }
    free(s); return 1;
}
static void savePoint(void) {
    if (!live()) { H->status(T(L"PT_ONLYRUN")); return; }
    if (CT->replaying) { H->status(T(L"PT_REPLAYING")); return; }
    int k = 0; for (int i = 1; i <= MAXPT; i++) if (!ptInfo(i, NULL, NULL, 0)) { k = i; break; }
    if (!k) { MessageBoxW(VIEW, T(L"PT_FULL"), L"Emulator", MB_ICONINFORMATION); return; }
    int wasPaused = CT->pause; CT->pause = 1; Sleep(60);   /* 저장하는 동안 멈춤 (기록 파일이 그 시각에서 끝나게) */
    double at = CT->vt;
    wchar_t dir[MAX_PATH], a[MAX_PATH], b[MAX_PATH]; ptPath(dir, k, L""); delTree(dir); mkdirs(dir);
    rp(a, L"session\\rec.txt"); ptPath(b, k, L"inputs.txt"); CopyFileW(a, b, FALSE);
    rp(a, L"session\\seed.txt"); ptPath(b, k, L"seed.txt"); CopyFileW(a, b, FALSE);
    rp(a, L"session\\base"); ptPath(b, k, L"base"); if (exists(a)) copyTree(a, b); else mkdirs(b);
    SYSTEMTIME st; GetLocalTime(&st); char t[160]; int n = snprintf(t, sizeof t, "%.1f\n%02d-%02d %02d:%02d:%02d\n", at, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    ptPath(b, k, L"at.txt"); writeA(b, t, (DWORD)n);
    CT->pause = wasPaused;
    wchar_t m[200]; _snwprintf(m, 200, T(L"PT_SAVED"), k, at / 1000); m[199] = 0; H->status(m); { wchar_t lg[240]; _snwprintf(lg, 240, L"[Emulator] %ls", m); lg[239] = 0; H->log(lg); }
}
static int PENDPT, PENDN, RETRYPT, RETRYN;   /* 실행 중에 지점을 고르면: ■ 로 멈추고 실행이 정말 끝난 뒤 (편집기가 끝을 받은 뒤) 에 불러옴 */
static void loadPoint(int k) {
    double at; if (!ptInfo(k, &at, NULL, 0)) return;
    if (PENDPT || RETRYPT) return;   /* 이미 불러오는 중 (두 번 눌러도 앞 실행을 또 멈추지 않게) */
    if (H->running()) {   /* 바로 다시 실행하면 편집기가 아직 앞 실행을 들고 있어 실행이 안 되고, 탭에 멈춘 마지막 화면만 남았음 */
        PENDPT = k; PENDN = 0; H->stop(); SetTimer(VIEW, 3, 40, NULL); H->status(T(L"PT_STOPPING")); return;
    }
    wchar_t a[MAX_PATH], b[MAX_PATH];
    ptPath(a, k, L"work"); delTree(a); ptPath(b, k, L"base"); copyTree(b, a);   /* 지점의 파일 = 처음 상태에서 다시 (재생이 그 지점까지 다시 만듦) */
    rp(a, L"session"); mkdirs(a);
    ptPath(a, k, L"inputs.txt"); rp(b, L"session\\rec.txt"); CopyFileW(a, b, FALSE);   /* 이어서 지점을 또 저장해도 처음부터의 입력이 다 있게 */
    ptPath(a, k, L"seed.txt"); rp(b, L"session\\seed.txt"); CopyFileW(a, b, FALSE);
    rp(b, L"session\\base"); delTree(b); ptPath(a, k, L"base"); copyTree(a, b);
    LOADPT = k;
    if (!H->run()) {   /* 앞 실행을 막 끝낸 직후에는 편집기가 아직 바쁠 수 있음 — 0.25 초마다 다시 (≤ 3 초) */
        LOADPT = 0;
        if (RETRYN < 12) { RETRYPT = k; RETRYN++; SetTimer(VIEW, 4, 250, NULL); return; }
        RETRYN = 0; H->status(T(L"RUN_FAIL")); { wchar_t lg[200]; _snwprintf(lg, 200, L"[Emulator] %ls", T(L"RUN_FAIL")); lg[199] = 0; H->log(lg); } return;
    }
    RETRYN = 0;
    wchar_t m[200]; _snwprintf(m, 200, T(L"PT_GOTO"), k, at / 1000); m[199] = 0; H->status(m);
    { wchar_t lg[240]; _snwprintf(lg, 240, L"[Emulator] %ls", m); lg[239] = 0; H->log(lg); }
}
static void pointMenu(void) {
    if (!projRoot()) return;
    HMENU m = CreatePopupMenu(), del = CreatePopupMenu(); int any = 0;
    for (int i = 1; i <= MAXPT; i++) { double at; wchar_t when[64]; if (!ptInfo(i, &at, when, 64)) continue; any = 1;
        wchar_t t[160]; _snwprintf(t, 160, T(L"PT_ITEM"), i, at / 1000, when); t[159] = 0;
        AppendMenuW(m, MF_STRING, ID_PT_FIRST + i, t); _snwprintf(t, 160, T(L"PT_N"), i); AppendMenuW(del, MF_STRING, ID_PT_DEL + i, t); }
    if (!any) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, T(L"PT_NONE"));
    else { AppendMenuW(del, MF_SEPARATOR, 0, NULL); AppendMenuW(del, MF_STRING, ID_PT_DELALL, T(L"DEL_ALL")); AppendMenuW(m, MF_SEPARATOR, 0, NULL); AppendMenuW(m, MF_POPUP, (UINT_PTR)del, T(L"DEL")); }
    RECT r; GetWindowRect(BT[2], &r);
    int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, r.left, r.bottom, 0, VIEW, NULL); DestroyMenu(m);
    if (c > ID_PT_FIRST && c <= ID_PT_FIRST + MAXPT) loadPoint(c - ID_PT_FIRST);
    else if (c > ID_PT_DEL && c <= ID_PT_DEL + MAXPT) { wchar_t d[MAX_PATH]; ptPath(d, c - ID_PT_DEL, L""); delTree(d); H->status(T(L"PT_DELETED")); }
    else if (c == ID_PT_DELALL && MessageBoxW(VIEW, T(L"PT_ASK_ALL"), L"Emulator", MB_OKCANCEL | MB_ICONWARNING) == IDOK) { wchar_t d[MAX_PATH]; rp(d, L"points"); delTree(d); H->status(T(L"PT_DELETED_ALL")); }
}
/* ▶ · 🐞 를 누른 순간 (JDH_EV_RUN) — 이 실행에만 들어갈 JDH_RUN_* */
static void onRun(void) {
    if (!H->runEnv || !projRoot()) return;
    H->tabOpen(VIEW, 1);
    wchar_t v[64], p[MAX_PATH], q[MAX_PATH];
    _snwprintf(v, 64, L"%llu", (unsigned long long)(UINT_PTR)SCREEN); H->runEnv(L"JDH_RUN_EMBED", v);
    if (CT) { CT->pause = 0; CT->replaying = 0; CT->frames = 0; CT->magic = 0; CT->speed = SPEED; }
    H->runEnv(L"JDH_RUN_CTRL", CTLF);
    rp(p, L"session"); mkdirs(p);
    rp(p, L"session\\rec.txt"); H->runEnv(L"JDH_RUN_REC", p);
    if (LOADPT) {   /* 지점 불러오기 */
        double at = 0; ptInfo(LOADPT, &at, NULL, 0);
        ptPath(q, LOADPT, L"inputs.txt"); H->runEnv(L"JDH_RUN_PLAY", q);
        _snwprintf(v, 64, L"%.1f", at); H->runEnv(L"JDH_RUN_PLAYTO", at > 0 ? v : NULL);
        ptPath(q, LOADPT, L"work"); H->runEnv(L"JDH_RUN_DATA", q);
        H->runEnv(L"JDH_RUN_SNAP", NULL);
        rp(q, L"session\\seed.txt"); char *s = readA(q, NULL); if (s) { MultiByteToWideChar(CP_UTF8, 0, s, -1, v, 64); v[63] = 0; for (wchar_t *z = v; *z; z++) if (*z < L'0' || *z > L'9') { *z = 0; break; } free(s); H->runEnv(L"JDH_RUN_SEED", v); }
        _snwprintf(WHEN, 96, T(L"PT_REPLAY_N"), LOADPT); LOADPT = 0;
    } else {   /* 새 실행 = 새 기록 (처음 파일 상태 · 난수 씨를 함께 남김 — 지점 저장에 씀) */
        writeA(p, "", 0);
        H->runEnv(L"JDH_RUN_PLAY", NULL); H->runEnv(L"JDH_RUN_PLAYTO", NULL); H->runEnv(L"JDH_RUN_DATA", NULL);
        rp(q, L"session\\base"); delTree(q); H->runEnv(L"JDH_RUN_SNAP", q);
        LARGE_INTEGER c; QueryPerformanceCounter(&c); unsigned long long sd = ((unsigned long long)c.QuadPart * 6364136223846793005ULL) ^ GetTickCount(); if (!sd) sd = 1;
        char sb[32]; int n = snprintf(sb, sizeof sb, "%llu", sd); rp(q, L"session\\seed.txt"); writeA(q, sb, (DWORD)n);
        MultiByteToWideChar(CP_UTF8, 0, sb, -1, v, 64); H->runEnv(L"JDH_RUN_SEED", v);
        wcscpy(WHEN, T(L"RUNNING_DOTS"));
    }
    KillTimer(VIEW, 2); RUNNING = 1; MSGT[0] = 0; ShowWindow(SCREEN, SW_HIDE); InvalidateRect(VIEW, NULL, FALSE);
}
static void onRunEnd(void) {
    RUNNING = 0; ShowWindow(SCREEN, SW_HIDE); WHEN[0] = 0;
    SetWindowTextW(BT[4], T(L"PAUSE")); InvalidateRect(VIEW, NULL, FALSE);
}

/* ---- 매크로 (줄 코드 → "ms d|u 키" 줄) ---- */
#define NMAC 5
static HWND MW, MLIST[NMAC], MRUN[NMAC], MREC[NMAC], MEDIT, MSAVE, MERR;
static int MSEL = 0, MRECING = -1, MRUNNING = -1; static double MREC0;
static void macPath(wchar_t *o, int k) { rp(o, L"macros\\%d.txt", k + 1); }
static char *macLoad(int k) { if (!ROOT[0]) return NULL; wchar_t p[MAX_PATH]; macPath(p, k); return readA(p, NULL); }
static void macName(int k, wchar_t *o, int on) {
    char *s = macLoad(k); _snwprintf(o, on, T(L"MAC_EMPTY_N"), k + 1);
    if (s && *s) { char *a = s; while (*a == ' ' || *a == '\t' || *a == '\r' || *a == '\n') a++;
        char nm[200] = ""; if ((a[0] == '/' && a[1] == '/') || a[0] == '#') { a += a[0] == '#' ? 1 : 2; while (*a == ' ') a++; int i = 0; while (a[i] && a[i] != '\n' && a[i] != '\r' && i < 60) { nm[i] = a[i]; i++; } nm[i] = 0; }
        wchar_t w[200]; MultiByteToWideChar(CP_UTF8, 0, nm[0] ? nm : "매크로", -1, w, 200); w[199] = 0; _snwprintf(o, on, L"%d.  %ls", k + 1, w); }
    free(s);
}
typedef struct { char *o; size_t n, cap; double t; int err; char msg[200]; } Mc;
static void mcEmit(Mc *c, double t, int down, const char *key) {
    char b[200]; int n = snprintf(b, sizeof b, "%.0f %c %s\n", t, down ? 'd' : 'u', key);
    if (c->n + n >= 8190) { c->err = 1; snprintf(c->msg, sizeof c->msg, "매크로가 너무 깁니다 (8 KB · repeat 를 줄이십시오)"); return; }
    memcpy(c->o + c->n, b, n); c->n += n; c->o[c->n] = 0;
}
static int argNums(const char *a, double *v, int max) { int n = 0; while (*a && n < max) { while (*a == ' ' || *a == ',' || *a == '\t') a++; if (!*a || *a == ')') break; char *e; v[n] = strtod(a, &e); if (e == a) return -1; n++; a = e; } return n; }
static int argStr(const char *a, char *o, int on) { while (*a == ' ') a++; char q = *a; if (q != '"' && q != '\'') return 0; a++; int i = 0; while (*a && *a != q && i < on - 1) o[i++] = *a++; o[i] = 0; return *a == q; }
/* 한 줄 실행 (repeat 는 compile 이 처리) · 돌려줌 0 = 됨 */
static int mcLine(Mc *c, const char *ln, int lno) {
    char nm[32]; int i = 0; const char *a = ln; while (*a == ' ' || *a == '\t') a++;
    if (!strncmp(a, "mac.", 4)) a += 4;
    while ((isalnum((unsigned char)a[i]) || a[i] == '_') && i < 31) { nm[i] = a[i]; i++; } nm[i] = 0;
    const char *p = a + i; while (*p == ' ') p++;
    if (!nm[0] || *p != '(') goto bad;
    p++; char s[120]; double v[4]; int k;
    if (!strcmp(nm, "wait") || !strcmp(nm, "sleep")) { if (argNums(p, v, 1) != 1 || v[0] < 0) goto badarg; c->t += v[0]; return 0; }
    if (!strcmp(nm, "key") || !strcmp(nm, "press") || !strcmp(nm, "tap")) { if (!argStr(p, s, sizeof s)) goto badarg; mcEmit(c, c->t, 1, s); mcEmit(c, c->t + 50, 0, s); c->t += 50; return 0; }
    if (!strcmp(nm, "keyDown") || !strcmp(nm, "key_down")) { if (!argStr(p, s, sizeof s)) goto badarg; mcEmit(c, c->t, 1, s); return 0; }
    if (!strcmp(nm, "keyUp") || !strcmp(nm, "key_up")) { if (!argStr(p, s, sizeof s)) goto badarg; mcEmit(c, c->t, 0, s); return 0; }
    if (!strcmp(nm, "text") || !strcmp(nm, "type")) { if (!argStr(p, s, sizeof s)) goto badarg; char k2[140]; snprintf(k2, sizeof k2, "text@%s", s); mcEmit(c, c->t, 1, k2); return 0; }
    if (!strcmp(nm, "wheel") || !strcmp(nm, "scroll")) { if (argNums(p, v, 1) != 1) goto badarg; snprintf(s, sizeof s, "wheel@%g", v[0]); mcEmit(c, c->t, 1, s); return 0; }
    k = argNums(p, v, 2);
    if (!strcmp(nm, "move") || !strcmp(nm, "mouseMove") || !strcmp(nm, "mouse_move")) { if (k != 2) goto badarg; snprintf(s, sizeof s, "move@%g;%g", v[0], v[1]); mcEmit(c, c->t, 1, s); return 0; }
    if (!strcmp(nm, "click")) { if (k != 2) goto badarg; snprintf(s, sizeof s, "move@%g;%g", v[0], v[1]); mcEmit(c, c->t, 1, s); snprintf(s, sizeof s, "click@%g;%g", v[0], v[1]); mcEmit(c, c->t, 1, s); mcEmit(c, c->t + 50, 0, s); c->t += 50; return 0; }
    if (!strcmp(nm, "mouseDown") || !strcmp(nm, "mouse_down")) { if (k != 2) goto badarg; snprintf(s, sizeof s, "click@%g;%g", v[0], v[1]); mcEmit(c, c->t, 1, s); return 0; }
    if (!strcmp(nm, "mouseUp") || !strcmp(nm, "mouse_up")) { if (k != 2) goto badarg; snprintf(s, sizeof s, "click@%g;%g", v[0], v[1]); mcEmit(c, c->t, 0, s); return 0; }
bad:
    snprintf(c->msg, sizeof c->msg, "%d번째 줄: 입력 명령만 쓸 수 있습니다 (key · keyDown · keyUp · click · mouseDown · mouseUp · move · wheel · text · wait · repeat)", lno); c->err = 1; return 1;
badarg:
    snprintf(c->msg, sizeof c->msg, "%d번째 줄: %s 의 인자가 잘못되었습니다", lno, nm); c->err = 1; return 1;
}
/* 줄들 (JB: repeat(n) { … } · 파이썬: for _ in range(n): + 들여쓰기 · repeat(n): 도) — 주석 // · # · 끝의 ; 는 무시 */
typedef struct { char t[240]; int ind, lno; } McL;
static int mcBlock(Mc *c, McL *L, int n, int i, int ind, int depth) {   /* L[i..] 중 들여쓰기 ind 이상 / } 전까지 · 돌려줌 = 다음 줄 */
    while (i < n && !c->err) {
        char *t = L[i].t;
        if (!strcmp(t, "}")) return i;                       /* JB 블록 끝 */
        if (L[i].ind < ind) return i;                        /* 파이썬 블록 끝 */
        int cnt = -1; char *b = NULL;
        if (!strncmp(t, "repeat", 6) || !strncmp(t, "loop", 4)) { b = strchr(t, '('); if (b) cnt = atoi(b + 1); }
        else if (!strncmp(t, "for ", 4) && strstr(t, "range(")) { b = strstr(t, "range(") + 6; cnt = atoi(b); }
        if (cnt >= 0) {
            if (depth > 6) { snprintf(c->msg, sizeof c->msg, "%d번째 줄: repeat 가 너무 깊습니다", L[i].lno); c->err = 1; return n; }
            size_t tl = strlen(t); int jb = tl && t[tl - 1] == '{', py = tl && t[tl - 1] == ':';
            if (!jb && !py) { snprintf(c->msg, sizeof c->msg, "%d번째 줄: repeat(n) { 또는 for _ in range(n): 로 쓰십시오", L[i].lno); c->err = 1; return n; }
            int body = i + 1, end = body;
            for (int r = 0; r < (cnt > 10000 ? 10000 : cnt) && !c->err; r++) end = mcBlock(c, L, n, body, jb ? 0 : L[i].ind + 1, depth + 1);
            if (cnt == 0) { end = body; while (end < n && (jb ? strcmp(L[end].t, "}") != 0 : L[end].ind > L[i].ind)) end++; }
            if (jb) { if (end >= n || strcmp(L[end].t, "}")) { snprintf(c->msg, sizeof c->msg, "%d번째 줄의 { 를 닫는 } 가 없습니다", L[i].lno); c->err = 1; return n; } end++; }
            i = end; continue;
        }
        mcLine(c, t, L[i].lno); i++;
    }
    return i;
}
static char *macCompile(const char *src, char *err, int en) {
    static McL L[600]; int n = 0, lno = 0;
    for (const char *p = src; p && *p && n < 600; ) {
        const char *e = strchr(p, '\n'); size_t len = e ? (size_t)(e - p) : strlen(p); lno++;
        char t[240]; if (len > 239) len = 239; memcpy(t, p, len); t[len] = 0;
        int ind = 0; char *a = t; while (*a == ' ' || *a == '\t') { ind += *a == '\t' ? 4 : 1; a++; }
        int inq = 0; for (char *q = a; *q; q++) { if (*q == '"' || *q == '\'') inq = !inq; if (!inq && ((*q == '/' && q[1] == '/') || *q == '#')) { *q = 0; break; } }
        size_t L2 = strlen(a); while (L2 && (a[L2 - 1] == ' ' || a[L2 - 1] == '\r' || a[L2 - 1] == '\t' || a[L2 - 1] == ';')) a[--L2] = 0;
        if (*a) { if (!strcmp(a, "{") && n) { strcat(L[n - 1].t, " {"); } else { snprintf(L[n].t, sizeof L[n].t, "%s", a); L[n].ind = ind; L[n].lno = lno; n++; } }
        p = e ? e + 1 : NULL;
    }
    Mc c; memset(&c, 0, sizeof c); c.o = malloc(8192); c.o[0] = 0;
    int i = mcBlock(&c, L, n, 0, 0, 0);
    if (!c.err && i < n) { snprintf(c.msg, sizeof c.msg, "%d번째 줄: 짝이 없는 } 입니다", L[i].lno); c.err = 1; }
    if (c.err) { snprintf(err, en, "%s", c.msg); free(c.o); return NULL; }
    return c.o;
}
/* 녹화: 기록 파일에서 [MREC0, 지금] 의 줄을 JB 줄 코드로 */
static char *recToCode(double t0, double t1, int k) {
    wchar_t p[MAX_PATH]; rp(p, L"session\\rec.txt"); char *s = readA(p, NULL); if (!s) return NULL;
    size_t cap = 65536, n = 0; char *o = malloc(cap); n += (size_t)snprintf(o, cap, "// 녹화 %d (게임 %.1f초 ~ %.1f초)\n", k + 1, t0 / 1000, t1 / 1000);
    double last = t0; char lastMove[64] = "";
    for (char *ln = s; ln && *ln; ) {
        char *e = strchr(ln, '\n'); if (e) *e = 0;
        double t = atof(ln); char *a = strchr(ln, ' '); char *key = a ? strchr(a + 1, ' ') : NULL;
        if (a && key && t >= t0 && t <= t1 && n < cap - 300) {
            int down = a[1] != 'u'; key++;
            char line[220] = "";
            if (!strncmp(key, "move@", 5)) { double x = 0, y = 0; sscanf(key + 5, "%lf;%lf", &x, &y); char mv[64]; snprintf(mv, sizeof mv, "%.0f;%.0f", x, y); if (!strcmp(mv, lastMove) || t - last < 30) goto next; snprintf(lastMove, sizeof lastMove, "%s", mv); snprintf(line, sizeof line, "move(%.0f, %.0f);", x, y); }
            else if (!strncmp(key, "click@", 6)) { double x = 0, y = 0; sscanf(key + 6, "%lf;%lf", &x, &y); snprintf(line, sizeof line, "%s(%.0f, %.0f);", down ? "mouseDown" : "mouseUp", x, y); }
            else if (!strncmp(key, "wheel@", 6)) snprintf(line, sizeof line, "wheel(%s);", key + 6);
            else if (!strncmp(key, "text@", 5)) snprintf(line, sizeof line, "text(\"%s\");", key + 5);
            else snprintf(line, sizeof line, "%s(\"%s\");", down ? "keyDown" : "keyUp", key);
            if (t - last >= 1) n += (size_t)snprintf(o + n, cap - n, "wait(%.0f);\n", t - last);
            last = t; n += (size_t)snprintf(o + n, cap - n, "%s\n", line);
        }
next:
        ln = e ? e + 1 : NULL;
    }
    free(s); return o;
}
static void macShow(int k) {
    MSEL = k; char *s = macLoad(k); wchar_t *w = NULL;
    if (s) { int L = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0); w = malloc(L * sizeof(wchar_t)); MultiByteToWideChar(CP_UTF8, 0, s, -1, w, L); free(s); }
    /* EDIT 은 줄 끝이 \r\n */
    if (w) { size_t L = wcslen(w), c = 0; for (size_t i = 0; i < L; i++) if (w[i] == L'\n') c++; wchar_t *o = malloc((L + c + 1) * sizeof(wchar_t)); size_t j = 0; for (size_t i = 0; i < L; i++) { if (w[i] == L'\n' && (i == 0 || w[i - 1] != L'\r')) o[j++] = L'\r'; o[j++] = w[i]; } o[j] = 0; free(w); w = o; }
    SetWindowTextW(MEDIT, w ? w : T(L"MAC_TPL"));
    free(w);
    for (int i = 0; i < NMAC; i++) { wchar_t t[120]; macName(i, t, 120); if (i == k) { wchar_t u[130]; _snwprintf(u, 130, L"▸ %ls", t); u[129] = 0; SetWindowTextW(MLIST[i], u); } else SetWindowTextW(MLIST[i], t); }
    SetWindowTextW(MERR, L"");
}
static int macSave(int k) {
    int L = GetWindowTextLengthW(MEDIT); wchar_t *w = malloc((L + 1) * sizeof(wchar_t)); GetWindowTextW(MEDIT, w, L + 1);
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL); char *s = malloc(n); WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL); free(w);
    char *d = s; for (char *q = s; *q; q++) if (*q != '\r') *d++ = *q; *d = 0;
    char err[240]; char *c = macCompile(s, err, sizeof err);
    if (!c) { wchar_t we[240]; MultiByteToWideChar(CP_UTF8, 0, err, -1, we, 240); we[239] = 0; SetWindowTextW(MERR, we); free(s); return 0; }
    free(c); wchar_t p[MAX_PATH]; rp(p, L"macros"); mkdirs(p); macPath(p, k); writeA(p, s, (DWORD)strlen(s)); free(s);
    SetWindowTextW(MERR, T(L"SAVED")); macShow(k); return 1;
}
static void macRun(int k) {
    if (MRUNNING == k && live()) { CT->macroStop++; MRUNNING = -1; H->status(T(L"MAC_STOPPED")); return; }
    if (!live()) { SetWindowTextW(MERR, T(L"MAC_NEEDRUN")); return; }
    char *s = macLoad(k); if (!s) { SetWindowTextW(MERR, T(L"MAC_EMPTY")); return; }
    char err[240]; char *c = macCompile(s, err, sizeof err); free(s);
    if (!c) { wchar_t we[240]; MultiByteToWideChar(CP_UTF8, 0, err, -1, we, 240); we[239] = 0; SetWindowTextW(MERR, we); return; }
    size_t L = strlen(c); if (L > sizeof CT->macro - 1) L = sizeof CT->macro - 1;
    memcpy(CT->macro, c, L); CT->macro[L] = 0; free(c); MemoryBarrier(); CT->macroSeq++;
    MRUNNING = k; wchar_t m[80]; _snwprintf(m, 80, T(L"MAC_RUN_N"), k + 1); m[79] = 0; H->status(m);
}
static void macRec(int k) {
    if (MRECING == k) {   /* 녹화 끝 */
        double t1 = live() ? CT->vt : MREC0; MRECING = -1;
        char *code = recToCode(MREC0, t1, k);
        if (code) { wchar_t p[MAX_PATH]; rp(p, L"macros"); mkdirs(p); macPath(p, k); writeA(p, code, (DWORD)strlen(code)); free(code); }
        macShow(k); SetWindowTextW(MERR, T(L"REC_SAVED")); return;
    }
    if (!live()) { SetWindowTextW(MERR, T(L"REC_NEEDRUN")); return; }
    MRECING = k; MREC0 = CT->vt; macShow(k); SetWindowTextW(MERR, T(L"RECORDING"));
}
static void macButtons(void) {
    if (!MW) return;
    int run = live() && CT->macroRun; if (MRUNNING >= 0 && !run && live()) { static int idle; if (++idle > 3) { MRUNNING = -1; idle = 0; } }
    for (int i = 0; i < NMAC; i++) { SetWindowTextW(MRUN[i], MRUNNING == i ? T(L"BTN_STOP") : T(L"BTN_RUN")); SetWindowTextW(MREC[i], MRECING == i ? T(L"BTN_RECEND") : T(L"BTN_REC")); }
}
static LRESULT CALLBACK MacProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_COMMAND: { int id = LOWORD(wp);
        if (id >= 100 && id < 100 + NMAC) macShow(id - 100);
        else if (id >= 200 && id < 200 + NMAC) macRun(id - 200);
        else if (id >= 300 && id < 300 + NMAC) macRec(id - 300);
        else if (id == 400) macSave(MSEL);
        macButtons(); return 0; }
    case WM_CTLCOLORSTATIC: if ((HWND)lp == MERR) { SetTextColor((HDC)wp, H->color(JDH_C_ACCENT)); SetBkColor((HDC)wp, GetSysColor(COLOR_BTNFACE)); return (LRESULT)GetSysColorBrush(COLOR_BTNFACE); } break;
    case WM_TIMER: macButtons(); return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); MW = NULL; MRECING = -1; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static void macWindow(void) {
    if (!projRoot()) { H->status(T(L"OPEN_PROJECT")); return; }
    if (MW) { ShowWindow(MW, SW_SHOWNORMAL); SetForegroundWindow(MW); return; }
    static int reg; if (!reg) { WNDCLASSW wc = {0}; wc.lpfnWndProc = MacProc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"JBEmuMacro"; wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE); wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW); RegisterClassW(&wc); reg = 1; }
    MW = CreateWindowExW(WS_EX_TOOLWINDOW, L"JBEmuMacro", T(L"MAC_TITLE"), WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT, 760, 560, H->main, NULL, GetModuleHandleW(NULL), NULL);
    HINSTANCE hi = GetModuleHandleW(NULL); int y = 12;
    HWND t = CreateWindowExW(0, L"STATIC", T(L"MAC_INTRO"), WS_CHILD | WS_VISIBLE, 12, y, 720, 20, MW, NULL, hi, NULL); SendMessageW(t, WM_SETFONT, (WPARAM)FONT, TRUE); y += 28;
    for (int i = 0; i < NMAC; i++) {
        MLIST[i] = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | BS_LEFT, 12, y, 210, 30, MW, (HMENU)(INT_PTR)(100 + i), hi, NULL);
        MRUN[i] = CreateWindowExW(0, L"BUTTON", T(L"BTN_RUN"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 226, y, 76, 30, MW, (HMENU)(INT_PTR)(200 + i), hi, NULL);
        MREC[i] = CreateWindowExW(0, L"BUTTON", T(L"BTN_REC"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 306, y, 76, 30, MW, (HMENU)(INT_PTR)(300 + i), hi, NULL);
        SendMessageW(MLIST[i], WM_SETFONT, (WPARAM)FONT, TRUE); SendMessageW(MRUN[i], WM_SETFONT, (WPARAM)FONT, TRUE); SendMessageW(MREC[i], WM_SETFONT, (WPARAM)FONT, TRUE);
        y += 34;
    }
    HWND hl = CreateWindowExW(0, L"STATIC", T(L"MAC_HELP"), WS_CHILD | WS_VISIBLE, 12, y + 6, 370, 250, MW, NULL, hi, NULL);
    SendMessageW(hl, WM_SETFONT, (WPARAM)FONT, TRUE);
    MEDIT = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN, 396, 40, 340, 400, MW, NULL, hi, NULL);
    { HFONT mono = CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas"); SendMessageW(MEDIT, WM_SETFONT, (WPARAM)mono, TRUE); }
    MSAVE = CreateWindowExW(0, L"BUTTON", T(L"BTN_SAVE"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 656, 448, 80, 30, MW, (HMENU)400, hi, NULL); SendMessageW(MSAVE, WM_SETFONT, (WPARAM)FONT, TRUE);
    MERR = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 396, 486, 340, 34, MW, NULL, hi, NULL); SendMessageW(MERR, WM_SETFONT, (WPARAM)FONT, TRUE);
    macShow(MSEL); macButtons(); SetTimer(MW, 1, 300, NULL);
    ShowWindow(MW, SW_SHOW);
}

/* ---- 탭 창 ---- */
static const wchar_t *BTXT[NBTN] = { L"BTN_RESHOOT", L"BTN_PTSAVE", L"BTN_PTLOAD", L"BTN_MACRO", L"PAUSE", L"BTN_SPEED1" };   /* 언어 파일의 키 */
static const int BID[NBTN] = { ID_EMU_AGAIN, ID_EMU_SAVEPT, ID_EMU_LOADPT, ID_EMU_MACRO, ID_EMU_PAUSE, ID_EMU_SPEED };
static void layoutBtns(int w) {   /* 오른쪽부터: 다시 찍기 · 지점 불러오기 · 지점 저장 · 매크로 생성 · 일시 정지 (사용자: 매크로 생성 옆에 지점 저장 · 지점 불러오기) */
    static const int ord[NBTN] = { 0, 2, 1, 3, 4, 5 }; int x = w - 12;   /* 배속 = 일시 정지 왼쪽 */
    for (int i = 0; i < NBTN; i++) { int k = ord[i], bw = k == 2 ? 108 : 92; x -= bw; if (BT[k]) MoveWindow(BT[k], x, 10, bw, 30, TRUE); x -= 6; }
    if (SCREEN) { RECT r; GetClientRect(VIEW, &r); int aw = r.right - 24 > 10 ? r.right - 24 : 10, ah = r.bottom - 64 > 10 ? r.bottom - 64 : 10;
        if (RESW > 0 && RESH > 0) MoveWindow(SCREEN, 12 + (aw > RESW ? (aw - RESW) / 2 : 0), 52 + (ah > RESH ? (ah - RESH) / 2 : 0), RESW, RESH, TRUE);   /* 정한 해상도 (가운데) */
        else MoveWindow(SCREEN, 12, 52, aw, ah, TRUE); }
}
/* ---- 화면 해상도 (설정 「기능」 탭의 단추 · 0.9.5a) ---- */
static void resPath(wchar_t *o) { wchar_t a[MAX_PATH]; DWORD k = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH); o[0] = 0; if (!k || k >= MAX_PATH - 60) return; _snwprintf(o, MAX_PATH, L"%ls\\JDH\\emulator\\screen.txt", a); o[MAX_PATH - 1] = 0; }
static void resLoad(void) { wchar_t p[MAX_PATH]; resPath(p); if (!p[0]) return; char *b = readA(p, NULL); if (!b) return; int w = 0, h = 0; if (sscanf(b, "%d %d", &w, &h) == 2 && w >= 0 && h >= 0 && w <= 8192 && h <= 8192) { RESW = w; RESH = h; } free(b); }
static void resSave(void) {
    wchar_t p[MAX_PATH]; resPath(p); if (!p[0]) return;
    { wchar_t d[MAX_PATH]; wcscpy(d, p); wchar_t *s1 = wcsrchr(d, L'\\'); if (s1) { *s1 = 0; wchar_t *s2 = wcsrchr(d, L'\\'); if (s2) { *s2 = 0; CreateDirectoryW(d, NULL); *s2 = L'\\'; } CreateDirectoryW(d, NULL); } }
    char b[64]; int n = snprintf(b, sizeof b, "%d %d\r\n", RESW, RESH); writeA(p, b, (DWORD)n);
}
enum { ID_RES_W = 7301, ID_RES_H, ID_RES_FIT, ID_RES_OK, ID_RES_CANCEL };
static int RESDONE; static HBRUSH RESBR;
static LRESULT CALLBACK ResProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CTLCOLORSTATIC: SetBkMode((HDC)wp, TRANSPARENT); SetTextColor((HDC)wp, H->color(JDH_C_TEXT)); return (LRESULT)RESBR;
    case WM_ERASEBKGND: { RECT r; GetClientRect(w, &r); FillRect((HDC)wp, &r, RESBR); return 1; }
    case WM_COMMAND:
        if (LOWORD(wp) == ID_RES_FIT) { SetDlgItemTextW(w, ID_RES_W, L"0"); SetDlgItemTextW(w, ID_RES_H, L"0"); return 0; }
        if (LOWORD(wp) == ID_RES_OK || LOWORD(wp) == IDOK) {
            BOOL a = FALSE, b = FALSE; UINT x = GetDlgItemInt(w, ID_RES_W, &a, FALSE), y = GetDlgItemInt(w, ID_RES_H, &b, FALSE);
            if (!a || !b || x > 8192 || y > 8192 || (!x) != (!y) || (x && (x < 64 || y < 64))) { MessageBoxW(w, T(L"RES_BAD"), L"Emulator", MB_ICONWARNING); return 0; }
            RESW = (int)x; RESH = (int)y; resSave(); { RECT r; GetClientRect(VIEW, &r); layoutBtns(r.right); InvalidateRect(VIEW, NULL, TRUE); }
            wchar_t t[160]; if (RESW) _snwprintf(t, 160, T(L"RES_SET"), RESW, RESH); else wcsncpy(t, T(L"RES_FITSET"), 159); t[159] = 0; H->status(t);
            RESDONE = 1; return 0;
        }
        if (LOWORD(wp) == ID_RES_CANCEL || LOWORD(wp) == IDCANCEL) { RESDONE = 1; return 0; }
        break;
    case WM_CLOSE: RESDONE = 1; return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
static HWND resCtl(HWND p, const wchar_t *cls, const wchar_t *t, DWORD st, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(!wcscmp(cls, L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, t, WS_CHILD | WS_VISIBLE | st, x, y, w, h, p, (HMENU)(INT_PTR)id, NULL, NULL); SendMessageW(c, WM_SETFONT, (WPARAM)FONT, TRUE); return c;
}
static void openRes(void *ud) {   /* 설정 창 위에 띄움 (owner = 그 창) */
    (void)ud; static int reg; HINSTANCE hi = GetModuleHandleW(NULL);
    if (!reg) { WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = ResProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"JBEmuRes"; RegisterClassExW(&wc); reg = 1; }
    if (RESBR) DeleteObject(RESBR); RESBR = CreateSolidBrush(H->color(JDH_C_PANEL));
    HWND own = GetActiveWindow(); RECT orc; GetWindowRect(own ? own : H->main, &orc);
    RECT rc = {0, 0, 420, 200}; AdjustWindowRectEx(&rc, WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME); int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
    HWND w = CreateWindowExW(WS_EX_DLGMODALFRAME, L"JBEmuRes", T(L"RES_TITLE"), WS_CAPTION | WS_SYSMENU | WS_POPUP, (orc.left + orc.right - ww) / 2, (orc.top + orc.bottom - wh) / 2, ww, wh, own, NULL, hi, NULL);
    if (!w) return;
    wchar_t v[16];
    resCtl(w, L"STATIC", T(L"RES_HINT"), 0, 20, 16, 380, 48, 0);
    resCtl(w, L"STATIC", T(L"RES_W"), 0, 20, 78, 60, 20, 0);
    _snwprintf(v, 16, L"%d", RESW); resCtl(w, L"EDIT", v, WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, 80, 74, 90, 26, ID_RES_W);
    resCtl(w, L"STATIC", L"×", SS_CENTER, 174, 78, 24, 20, 0);
    resCtl(w, L"STATIC", T(L"RES_H"), 0, 204, 78, 60, 20, 0);
    _snwprintf(v, 16, L"%d", RESH); resCtl(w, L"EDIT", v, WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, 264, 74, 90, 26, ID_RES_H);
    resCtl(w, L"BUTTON", T(L"RES_FIT"), WS_TABSTOP | BS_PUSHBUTTON, 20, 150, 120, 30, ID_RES_FIT);
    resCtl(w, L"BUTTON", T(L"RES_CANCEL"), WS_TABSTOP | BS_PUSHBUTTON, 220, 150, 84, 30, ID_RES_CANCEL);
    resCtl(w, L"BUTTON", T(L"RES_OK"), WS_TABSTOP | BS_DEFPUSHBUTTON, 312, 150, 88, 30, ID_RES_OK);
    if (own) EnableWindow(own, FALSE);
    ShowWindow(w, SW_SHOW); SetFocus(GetDlgItem(w, ID_RES_W)); SendDlgItemMessageW(w, ID_RES_W, EM_SETSEL, 0, -1);
    RESDONE = 0; MSG m;
    while (!RESDONE && GetMessageW(&m, NULL, 0, 0)) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) break;
        if (!IsDialogMessageW(w, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    if (own) EnableWindow(own, TRUE); DestroyWindow(w); if (own) SetForegroundWindow(own);
}
static void paint(HWND h, HDC dc) {
    RECT r; GetClientRect(h, &r);
    HBRUSH bg = CreateSolidBrush(H->color(JDH_C_BG)); FillRect(dc, &r, bg); DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, FONTB); SetTextColor(dc, H->color(JDH_C_TEXT));
    int bx = r.right - 12 - (92 * 5 + 108 + 6 * 6) - 8;
    RECT tr = {12, 12, bx, 40}; DrawTextW(dc, T(L"TAB"), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, FONT); SetTextColor(dc, RUNNING ? H->color(JDH_C_ACCENT) : H->color(JDH_C_DIM));
    RECT wr = {130, 12, bx, 40}; DrawTextW(dc, WHEN, -1, &wr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    RECT area = {12, 52, r.right - 12, r.bottom - 12};
    if (RUNNING) {
        if (!IsWindowVisible(SCREEN)) { SetTextColor(dc, H->color(JDH_C_DIM)); DrawTextW(dc, T(L"RUN_HINT"), -1, &area, DT_LEFT | DT_WORDBREAK); }
    } else if (SHOT && !MSGT[0]) {
        int aw = area.right - area.left, ah = area.bottom - area.top; double k = (double)aw / SW; if ((double)ah / SH < k) k = (double)ah / SH; if (k > 1) k = 1;
        int dw = (int)(SW * k), dh = (int)(SH * k), x = area.left + (aw - dw) / 2, y = area.top + (ah - dh) / 2;
        HDC m = CreateCompatibleDC(dc); HGDIOBJ ob = SelectObject(m, SHOT); SetStretchBltMode(dc, HALFTONE); SetBrushOrgEx(dc, 0, 0, NULL);
        StretchBlt(dc, x, y, dw, dh, m, 0, 0, SW, SH, SRCCOPY); SelectObject(m, ob); DeleteDC(m);
        HPEN pn = CreatePen(PS_SOLID, 1, H->color(JDH_C_LINE)); HGDIOBJ op = SelectObject(dc, pn), obr = SelectObject(dc, GetStockObject(NULL_BRUSH)); Rectangle(dc, x - 1, y - 1, x + dw + 1, y + dh + 1); SelectObject(dc, op); SelectObject(dc, obr); DeleteObject(pn);
    } else {
        SetTextColor(dc, wcsstr(MSGT, L"✖") ? H->color(JDH_C_ERROR) : H->color(JDH_C_DIM));
        DrawTextW(dc, MSGT[0] ? MSGT : T(L"PRESS_RESHOOT"), -1, &area, DT_LEFT | DT_WORDBREAK);
    }
    SelectObject(dc, of);
}
static void tick(void) {   /* 0.2초마다: 실행 상태 → 글 · 단추 */
    if (!RUNNING) return;
    if (!H->running()) { onRunEnd(); return; }
    if (!live()) return;
    if (CT->frames > 0 && !IsWindowVisible(SCREEN)) { ShowWindow(SCREEN, SW_SHOW); InvalidateRect(VIEW, NULL, FALSE); H->log(T(L"LOG_EMBED")); }
    wchar_t w[96];
    if (CT->replaying) _snwprintf(w, 96, T(L"ST_REPLAY"), CT->vt / 1000);
    else _snwprintf(w, 96, T(L"ST_LINE"), CT->paused ? T(L"ST_P") : T(L"ST_R"), CT->vt / 1000, CT->macroRun ? T(L"ST_MACRO") : L"");
    if (SPEED != 100) { size_t n = wcslen(w); _snwprintf(w + n, 96 - n, L" · %g×", SPEED / 100.0); }
    w[95] = 0; if (wcscmp(w, WHEN)) { wcscpy(WHEN, w); RECT r = {130, 0, 2000, 50}; InvalidateRect(VIEW, &r, FALSE); }
    SetWindowTextW(BT[4], CT->pause ? T(L"RESUME") : T(L"PAUSE"));
}
static LRESULT CALLBACK ViewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC wdc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HDC dc = CreateCompatibleDC(wdc); HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom); HGDIOBJ ob = SelectObject(dc, bm);
        paint(h, dc); BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: layoutBtns(LOWORD(lp)); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_TIMER: if (wp == 4) { KillTimer(h, 4); int k = RETRYPT; RETRYPT = 0; if (k) loadPoint(k); return 0; }
        if (wp == 3) { if (!H->running()) { KillTimer(h, 3); int k = PENDPT; PENDPT = 0; if (k) loadPoint(k); } else if (++PENDN > 150) { KillTimer(h, 3); PENDPT = 0; H->status(T(L"RUN_FAIL")); } return 0; }   /* 앞 실행이 끝나길 기다림 (≤ 6 초) */
        if (wp == 1) tick(); else if (wp == 2) { KillTimer(h, 2); if (!RUNNING && !H->running()) capture(); } return 0;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_EMU_AGAIN: capture(); return 0;
        case ID_EMU_MACRO: macWindow(); return 0;
        case ID_EMU_SAVEPT: if (projRoot()) savePoint(); return 0;
        case ID_EMU_LOADPT: pointMenu(); return 0;
        case ID_EMU_PAUSE: togglePause(); tick(); return 0;
        case ID_EMU_SPEED: speedMenu(); tick(); return 0;
        }
        if (LOWORD(wp) > ID_PT_FIRST && LOWORD(wp) <= ID_PT_FIRST + MAXPT) { loadPoint(LOWORD(wp) - ID_PT_FIRST); return 0; }   /* 지점 불러오기 (메뉴와 같음 · 편집기 자체 시험이 씀) */
        break;
    case WM_EMU_DONE: {
        if (wp) { HBITMAP b = (HBITMAP)LoadImageW(NULL, BMP, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION);
            if (b) { if (SHOT) DeleteObject(SHOT); SHOT = b; BITMAP bi; GetObjectW(b, sizeof bi, &bi); SW = bi.bmWidth; SH = bi.bmHeight; MSGT[0] = 0;
                SYSTEMTIME st; GetLocalTime(&st); if (!RUNNING) _snwprintf(WHEN, 96, T(L"SHOT_AT"), st.wHour, st.wMinute, st.wSecond); H->log(T(L"LOG_SHOT")); }
            else setMsg(T(L"SHOT_READ_FAIL")); }
        if (!wp || !SHOT) { wchar_t lg[300]; _snwprintf(lg, 300, T(L"LOG_SHOT_FAIL"), MSGT); lg[299] = 0; H->log(lg); }
        BUSY = 0; EnableWindow(BT[0], TRUE); InvalidateRect(h, NULL, FALSE);
        if (AGAIN) { AGAIN = 0; capture(); }
        return 0; }
    }
    return CallWindowProcW(OLDPROC, h, msg, wp, lp);
}
/* Alt+Space = 일시 정지 (Dev. 쪽에 포커스가 있을 때 · 게임 창 안에서는 실행기가 직접) */
static int onKey(UINT msg, WPARAM wp, LPARAM lp, HWND to, void *ud) {
    (void)lp; (void)to; (void)ud;
    if (msg == WM_SYSKEYDOWN && wp == VK_SPACE && live()) { if (!(lp & 0x40000000)) { togglePause(); tick(); } return 1; }
    return 0;
}
static void openTab(void *ud) { (void)ud; H->tabOpen(VIEW, 1); if (!SHOT && !BUSY && !RUNNING) capture(); }
static void onEvent(int ev, const wchar_t *arg, void *ud) {
    (void)ud; (void)arg;
    if (ev == JDH_EV_PROJECT) { ROOT[0] = 0; if (SHOT) { DeleteObject(SHOT); SHOT = NULL; } WHEN[0] = 0; H->tabOpen(VIEW, 0); capture(); if (MW) DestroyWindow(MW); }   /* 늘 있는 탭 */
    else if (ev == JDH_EV_SAVE) { if (!RUNNING) SetTimer(VIEW, 2, 1500, NULL); }   /* 조금 뒤에 (▶ 가 저장한 바로 뒤라면 실행과 부딪치지 않게) */
    else if (ev == JDH_EV_RUN) onRun();
    else if (ev == JDH_EV_RUNEND) { onRunEnd(); }
    else if (ev == JDH_EV_THEME) InvalidateRect(VIEW, NULL, FALSE);
}
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (h->api < 2) return 0;   /* 표준 API = API II */
    H = h;
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    _snwprintf(BMP, MAX_PATH, L"%lsjdh-emulator-%lu.bmp", tmp, GetCurrentProcessId()); BMP[MAX_PATH - 1] = 0;
    _snwprintf(CTLF, MAX_PATH, L"%lsjdh-emulator-%lu.ctl", tmp, GetCurrentProcessId()); CTLF[MAX_PATH - 1] = 0;
    { HANDLE f = CreateFileW(CTLF, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, 0, NULL); if (f != INVALID_HANDLE_VALUE) { char z[sizeof(EmuCtl)]; memset(z, 0, sizeof z); DWORD w; WriteFile(f, z, sizeof z, &w, NULL); CloseHandle(f); } }
    ctlMap();
    srand(GetTickCount());
    FONT = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FONTB = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    VIEW = h->tabView(T(L"TAB")); if (!VIEW) return 0;
    OLDPROC = (WNDPROC)SetWindowLongPtrW(VIEW, GWLP_WNDPROC, (LONG_PTR)ViewProc);
    SetWindowLongPtrW(VIEW, GWL_STYLE, GetWindowLongPtrW(VIEW, GWL_STYLE) | WS_CLIPCHILDREN);
    SCREEN = CreateWindowExW(0, L"STATIC", NULL, WS_CHILD | SS_BLACKRECT | WS_CLIPCHILDREN, 12, 52, 100, 100, VIEW, NULL, NULL, NULL);   /* 게임 창이 끼워질 자리 (▶ 실행 중) */
    for (int i = 0; i < NBTN; i++) { BT[i] = CreateWindowExW(0, L"BUTTON", T(BTXT[i]), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 10, 92, 30, VIEW, (HMENU)(INT_PTR)BID[i], NULL, NULL); SendMessageW(BT[i], WM_SETFONT, (WPARAM)FONT, TRUE); }
    spdLabel();
    resLoad();
    { RECT r; GetClientRect(VIEW, &r); layoutBtns(r.right); }   /* 창은 이미 크기가 정해져 있음 (WM_SIZE 가 다시 오지 않을 수 있음) */
    SetTimer(VIEW, 1, 200, NULL);
    h->command(T(L"MENU"), L"Ctrl+Shift+E", openTab, NULL);
    h->button(L"▣", T(L"BTN_TIP"), openTab, NULL);   /* 도구 막대 「셸 열기」 왼쪽 */
    h->on(onEvent, NULL);
    h->key(onKey, NULL);
    if (JDH_HAS_SETTING(h)) h->setting(T(L"RES_BTN"), openRes, NULL);   /* 설정 「기능」 탭 (0.9.5a · 예전 Dev. 에는 없음) */
    if (!h->runEnv) h->log(T(L"NO_RUNENV"));
    if (h->project()[0]) { h->tabOpen(VIEW, 0); capture(); }   /* 이미 프로젝트가 열려 있으면 */
    h->log(T(L"LOG_ON"));
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) { if (SHOT) DeleteObject(SHOT); DeleteFileW(BMP); if (CT) UnmapViewOfFile(CT); DeleteFileW(CTLF); }
