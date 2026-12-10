/* Emulator — JawBreaker Dev. 공식 플러그인 (표준 API = API II · 0.9.3)
 *   도구 막대 「셸 열기」 왼쪽의 ▣ 단추 · ☰ · Ctrl+Shift+E 로 엶 · 탭 줄에 늘 「초기 실행 예시」 탭 (프로젝트를 열면 맨 앞에)
 *   ① 실행 전: 그 프로젝트를 창을 숨긴 채 실행해 시작 직후 (게임 시각 1 ms · 시작 코드가 다 그린 첫 화면 · 0.9.7a) 를 탭 크기로 찍어 보여 줌 (jdh run … --shot --hide · <이름>-preview.exe)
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
 *   ⑥ 「편집」 (0.9.6b · 시범적 기능) = 일시 정지한 채 오브젝트를 누르고 손잡이로 옮기기 · 돌리기 · 크기 · 피벗 (W · E · R · T · 게임 화면 오른쪽 위 단추 넷) — 실행 중에만 바뀜 (코드는 그대로)
 *      오른쪽 칸: 위치 · 돌림 · 크기 칸 · 자유 시점 (슬라이더 · 바라보는 곳) · 「코드 열기」 (만든 줄) · 「코드로 복사」 · 「코드에 적용」 (간단한 줄만)
 *      「ModelList」 = 고른 3D 오브젝트 · 묶음을 ModelList 플러그인 (사이드바) 에 (실행기 「model id」 → modellist_open)
 *      오른쪽 끌기 = 시점 돌리기 · 가운데 끌기 = 옮기기 · 휠 = 가까이 / 멀리 · 같은 것을 또 누르면 묶음 안의 부분 (편집 채널 = 제어 파일의 cmd · reply)
 *   컴파일러는 건드리지 않음 — 설치된 jdh 를 그대로 부름 (API II 규칙 · runEnv 는 JDH_RUN_* 만)
 *   만들기: jdh plugin build sdk/plugins/emulator → jdh plugin pack sdk/plugins/emulator
 */
#include "jdh_plugin.h"
#include <wchar.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <commctrl.h>

#define WM_EMU_DONE (WM_APP + 71)
enum { ID_EMU_AGAIN = 7101, ID_EMU_MACRO, ID_EMU_SAVEPT, ID_EMU_LOADPT, ID_EMU_PAUSE, ID_EMU_SPEED, ID_EMU_EDIT, ID_EMU_FULL, ID_EMU_FREE, ID_EMU_TSL, ID_EMU_TSEC, ID_OBJ_TREE, ID_OBJ_CLR, ID_SPD_FIRST = 7150, ID_PT_FIRST = 7200, ID_PT_DEL = 7220, ID_PT_DELALL = 7240 };
#define NBTN 9
#define MAXPT 9
static const JdhHost *H;
static const wchar_t *T(const wchar_t *key) { return jdhTr(H, L"emulator", key, key); }   /* 보이는 글 = lang\<언어>.json (0.9.5) */
static HWND VIEW, SCREEN, BT[NBTN]; static int BTNL = 400;   /* BTNL = 맨 왼쪽 단추의 x (머리 글이 그 앞까지) */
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
typedef struct { int magic; volatile int pause, paused, macroSeq, macroStop, macroRun; volatile double vt; volatile int replaying, pid, frames, speed; char macro[8192];
    volatile int cmdSeq, cmdDone; char cmd[1024]; char reply[32768]; } EmuCtl;   /* speed = 배속 × 100 · (0.9.6b) cmd → reply = 편집 채널 (runtime/src/gfx.c gfx_emu_cmd) */
static EmuCtl *CT; static wchar_t CTLF[MAX_PATH];
static int EDIT, EXPON;   /* (0.9.6b) 편집 모드 · 시범적 기능이 켜짐 */
/* (0.9.7a · 시범적 기능) 시점 슬라이더 · 전체화면 · 오브젝트 창 (폴더 아래) · 오버레이의 ModelList 요청 */
static HWND TSL, TSEC, TTOT, OBJW, OTREE, OCLR; static WNDPROC OLDOBJ; static char *OIDS[4096]; static int NOID; static unsigned OHASH;
static int TMAXMS, TLON, SEEKMS = -1, SEEKGO, PENDSEEK, PENDSN, RETRYSEEK, RETRYSN, FULL, MLSEEN = -1, TDRAG, OBJTICK; static double MTICK[64]; static int NMT, NMTSHOWN = -1;
#define HDRH (EXPON ? 86 : 52)   /* 머리 높이 (시점 슬라이더 줄이 있으면 두 줄) */
static void edShow(int on); static void layoutBtns(int w); static void freeLabel(int on);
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
static int devAtLeast(int a, int b, int c, int l) {   /* Dev. 판 (H->version · 예: 0.9.7a) ≥ a.b.c + 글자 l (0 = 없음) */
    int x = 0, y = 0, z = 0; wchar_t ch = 0; if (!H || !H->version || swscanf(H->version, L"%d.%d.%d%lc", &x, &y, &z, &ch) < 3) return 0;
    int lt = (ch >= L'a' && ch <= L'z') ? ch - L'a' + 1 : 0;
    return x != a ? x > a : y != b ? y > b : z != c ? z > c : lt >= l;
}
static DWORD WINAPI shotThread(LPVOID arg) {
    Job *j = (Job *)arg; wchar_t jdh[MAX_PATH], cmd[MAX_PATH * 4];
    GetModuleFileNameW(NULL, jdh, MAX_PATH); wchar_t *sl = wcsrchr(jdh, L'\\'); if (sl) *sl = 0; wcscat(jdh, L"\\jdh.exe");
    DeleteFileW(BMP);
    _snwprintf(cmd, MAX_PATH * 4, L"\"%ls\" run \"%ls\" --shot \"%ls\" --shot-at %d --size %dx%d --hide --mute", jdh, j->proj, BMP, devAtLeast(0, 9, 7, 1) ? 1 : 1500, j->w, j->h);   /* 1 ms 시작 화면은 0.9.7a 실행기부터 (그 전 실행기는 시작 코드 전에 찍혀 빈 화면) */ cmd[MAX_PATH * 4 - 1] = 0;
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
    RECT r; GetClientRect(VIEW, &r); int w = r.right - 24, h = r.bottom - HDRH - 12; if (w < 160) w = 160; if (h < 120) h = 120;   /* (0.9.7a) 실행 화면과 같은 크기 (머리 높이 HDRH) · 정한 해상도가 있으면 그것 */
    if (RESW > 0 && RESH > 0) { w = RESW; h = RESH; }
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
    { const wchar_t *pj = H->project(); _snwprintf(q, MAX_PATH, L"%ls\\build\\jdh", pj); q[MAX_PATH - 1] = 0; mkdirs(q); wcsncat(q, L"\\pcd.txt", MAX_PATH - wcslen(q) - 1); DeleteFileW(q); H->runEnv(L"JDH_RUN_PCD", q); }   /* (0.10.0a) PageJaw 페이지 좌표 → LayerCake */
    H->runEnv(L"JDH_RUN_EDIT", EXPON ? L"1" : NULL); H->runEnv(L"JDH_RUN_PLAYPAUSE", NULL);   /* (0.9.7a) 게임 화면 우클릭 = 오버레이 (시범적 기능) */
    MLSEEN = -1; NMTSHOWN = -1;
    if (SEEKGO) {   /* (0.9.7a) 시점 슬라이더: 처음부터 그 시각까지 빨리 감고 멈춤 */
        SEEKGO = 0;
        rp(q, L"session\\seek.txt"); H->runEnv(L"JDH_RUN_PLAY", q);
        _snwprintf(v, 64, L"%d", SEEKMS > 0 ? SEEKMS : 1); H->runEnv(L"JDH_RUN_PLAYTO", v); H->runEnv(L"JDH_RUN_PLAYPAUSE", L"1");
        rp(q, L"session\\seekwork"); H->runEnv(L"JDH_RUN_DATA", q);
        H->runEnv(L"JDH_RUN_SNAP", NULL);
        rp(q, L"session\\seed.txt"); char *s = readA(q, NULL); if (s) { MultiByteToWideChar(CP_UTF8, 0, s, -1, v, 64); v[63] = 0; for (wchar_t *z = v; *z; z++) if (*z < L'0' || *z > L'9') { *z = 0; break; } free(s); H->runEnv(L"JDH_RUN_SEED", v); }
        _snwprintf(WHEN, 96, T(L"TS_GOING"), SEEKMS / 1000.0); WHEN[95] = 0;
    } else if (LOADPT) {   /* 지점 불러오기 */
        double at = 0; ptInfo(LOADPT, &at, NULL, 0);
        ptPath(q, LOADPT, L"inputs.txt"); H->runEnv(L"JDH_RUN_PLAY", q);
        _snwprintf(v, 64, L"%.1f", at); H->runEnv(L"JDH_RUN_PLAYTO", at > 0 ? v : NULL);
        ptPath(q, LOADPT, L"work"); H->runEnv(L"JDH_RUN_DATA", q);
        H->runEnv(L"JDH_RUN_SNAP", NULL);
        rp(q, L"session\\seed.txt"); char *s = readA(q, NULL); if (s) { MultiByteToWideChar(CP_UTF8, 0, s, -1, v, 64); v[63] = 0; for (wchar_t *z = v; *z; z++) if (*z < L'0' || *z > L'9') { *z = 0; break; } free(s); H->runEnv(L"JDH_RUN_SEED", v); }
        _snwprintf(WHEN, 96, T(L"PT_REPLAY_N"), LOADPT); TLON = 0; TMAXMS = (int)at; NMT = 0; LOADPT = 0;
    } else {   /* 새 실행 = 새 기록 (처음 파일 상태 · 난수 씨를 함께 남김 — 지점 저장에 씀) */
        writeA(p, "", 0);
        H->runEnv(L"JDH_RUN_PLAY", NULL); H->runEnv(L"JDH_RUN_PLAYTO", NULL); H->runEnv(L"JDH_RUN_DATA", NULL);
        rp(q, L"session\\base"); delTree(q); H->runEnv(L"JDH_RUN_SNAP", q);
        LARGE_INTEGER c; QueryPerformanceCounter(&c); unsigned long long sd = ((unsigned long long)c.QuadPart * 6364136223846793005ULL) ^ GetTickCount(); if (!sd) sd = 1;
        char sb[32]; int n = snprintf(sb, sizeof sb, "%llu", sd); rp(q, L"session\\seed.txt"); writeA(q, sb, (DWORD)n);
        MultiByteToWideChar(CP_UTF8, 0, sb, -1, v, 64); H->runEnv(L"JDH_RUN_SEED", v);
        wcscpy(WHEN, T(L"RUNNING_DOTS")); TLON = 0; TMAXMS = 0; NMT = 0;
    }
    if (OBJW && H->belowOn) H->belowOn(OBJW, 1);   /* (0.9.7a) 오브젝트 창 (실행 중에만) */
    KillTimer(VIEW, 2); RUNNING = 1; MSGT[0] = 0; ShowWindow(SCREEN, SW_HIDE); InvalidateRect(VIEW, NULL, FALSE);
}
static void onRunEnd(void) {
    RUNNING = 0; ShowWindow(SCREEN, SW_HIDE); WHEN[0] = 0;
    if (!PENDSEEK && !SEEKGO) { if (OBJW && H->belowOn) { H->belowOn(OBJW, 0); if (OTREE) TreeView_DeleteAllItems(OTREE); OHASH = 0; } if (TSL) { EnableWindow(TSL, FALSE); EnableWindow(TSEC, FALSE); } }
    if (EDIT) { EDIT = 0; edShow(0); SetWindowTextW(BT[6], T(L"BTN_EDIT")); { RECT rc; GetClientRect(VIEW, &rc); layoutBtns(rc.right); } }
    freeLabel(0); SetWindowTextW(BT[4], T(L"PAUSE")); InvalidateRect(VIEW, NULL, FALSE);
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
            int down = a[1] != 'u' && a[1] != 'U'; key++;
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
    if (NMT < 64) MTICK[NMT++] = CT->vt;   /* (0.9.7a) 시점 슬라이더에 매크로 시작 눈금 */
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

/* ---- (0.9.6b) 편집 — 실행기의 편집 채널 (cmd → reply) 로 고르기 · 옮기기 · 자유 시점 ---- */
#define PW 262   /* 오른쪽 칸 폭 */
enum { ID_ED_MOVE = 7401, ID_ED_ROT, ID_ED_SCALE, ID_ED_APPLY, ID_ED_GOTO, ID_ED_COPY, ID_ED_PATCH, ID_ED_ML, ID_ED_CAM, ID_ED_CAMOFF, ID_ED_YAW, ID_ED_PITCH, ID_ED_DIST, ID_ED_FOV, ID_ED_PIVOT, ID_ED_PCD, ID_ED_TBR, ID_ED_TBRM, ID_ED_TBRSAVE, ID_ED_E0 = 7430, ID_ED_TBRE0 = 7460, ID_ED_T0 = 7450 };
static int EDSEQ = -1; static HWND EP[64]; static int nEP; static HWND EE[12], ET[3], ETB[4], ESEL, ETOOL[4], ECAM;
static char SEL[128], SELKIND[16], SELFILE[260]; static int SELLINE; static double SV[12]; static int SELHB;   /* 고른 것: pos · rot · scale · 피벗 (SELHB = 몸 · 콜라이더가 있어 피벗을 쓸 수 있음) */
static double CAMV[7]; static int CAMON;
static HWND EPCD; static double PCDM[3];   /* (0.10.0a) 「페이지 좌표」: 2D 위치를 페이지 px 로 보이고 고침 (실행기 pcd 명령 · 페이지 x = A + B·x · y = C − B·y) */
static int ctlCmd(const char *c, char *rep, int cap);
static int pcdNow(void) {
    if (!EPCD || SendMessageW(EPCD, BM_GETCHECK, 0, 0) != BST_CHECKED || strcmp(SELKIND, "2d")) return 0;
    char r[256]; if (!ctlCmd("pcd", r, sizeof r)) return 0; double m[6]; int on = 0;
    if (sscanf(r, "ok\t%d\t%lf\t%lf\t%lf\t%lf\t%lf\t%lf", &on, &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) != 7 || !on || fabs(m[4]) < 1e-9) return 0;
    PCDM[0] = m[3]; PCDM[1] = m[4]; PCDM[2] = m[5]; return 1;
}
static int ctlCmd(const char *c, char *rep, int cap) {
    if (rep && cap) rep[0] = 0;
    if (!live()) return 0;
    int sq = CT->cmdSeq + 1; strncpy(CT->cmd, c, sizeof CT->cmd - 1); CT->cmd[sizeof CT->cmd - 1] = 0; MemoryBarrier(); CT->cmdSeq = sq;
    for (int i = 0; i < 200; i++) { if (CT->cmdDone == sq) { MemoryBarrier(); if (rep) { strncpy(rep, CT->reply, cap - 1); rep[cap - 1] = 0; } return 1; } Sleep(2); }
    return 0;   /* 실행기가 바쁨 (0.4 초) */
}
static HWND epAdd(const wchar_t *cls, const wchar_t *t, DWORD st, int id) {
    HWND c = CreateWindowExW(!wcscmp(cls, L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, t, WS_CHILD | st, 0, 0, 10, 10, VIEW, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)FONT, TRUE); if (nEP < 64) EP[nEP++] = c; return c;
}
static const wchar_t *ELAB[4] = { L"ED_POS", L"ED_ROT", L"ED_SCALE", L"ED_PIVOT" };
static HWND ELBL[4], ECAML[5];
static HWND ETBR, ETBRM, ETBRL[3], ETBRE[3], ETBRS;   /* (0.10.1) 「지형 붓」 (Terra) — 켜면 게임 화면 왼쪽 끌기 = 지형 고치기 · 「지형 저장」 = terrain\id-height.png (+ splat) + 코드 줄 복사 */
static double getNum(HWND e, int *ok);
static void tbrSend(void) {
    char r[128]; if (!ETBR || SendMessageW(ETBR, BM_GETCHECK, 0, 0) != BST_CHECKED) { ctlCmd("terbrush off", r, sizeof r); return; }
    static const char *M[7] = {"raise", "lower", "flatten", "smooth", "paint", "cavecut", "cavefill"}; int m = (int)SendMessageW(ETBRM, CB_GETCURSEL, 0, 0); if (m < 0 || m > 6) m = 0;   /* (0.10.1) 5 · 6 = 동굴 파기 · 메우기 (Terra 동굴) */
    int ok = 1; double rad = getNum(ETBRE[0], &ok), st = getNum(ETBRE[1], &ok), ly = getNum(ETBRE[2], &ok);
    if (!ok || !(rad > 0) || st < 0) { H->status(T(L"ED_TBRBAD")); ctlCmd("terbrush off", r, sizeof r); return; }
    char c[160]; snprintf(c, sizeof c, "terbrush %s %g %g %d", M[m], rad, st > 1 ? 1 : st, ly < 1 ? 1 : (int)ly); ctlCmd(c, r, sizeof r);
    if (!strncmp(r, "err", 3)) { wchar_t w[200]; MultiByteToWideChar(CP_UTF8, 0, r, -1, w, 200); w[199] = 0; H->status(w); }
}
static void tbrSave(void) {
    const wchar_t *pj = H->project(); if (!pj || !*pj) { H->status(T(L"ED_TBRNOPJ")); return; }
    char L[4096]; if (!ctlCmd("terlist", L, sizeof L)) { H->status(T(L"NOT_RUNNING")); return; }
    wchar_t dir[MAX_PATH]; _snwprintf(dir, MAX_PATH, L"%ls\\terrain", pj); dir[MAX_PATH - 1] = 0; CreateDirectoryW(dir, NULL);
    char d8[MAX_PATH * 3]; WideCharToMultiByte(CP_UTF8, 0, dir, -1, d8, sizeof d8, NULL, NULL);
    char code[8192]; int n = 0, cnt = 0; code[0] = 0;
    for (char *ln = strchr(L, '\n'); ln; ln = strchr(ln, '\n')) { ln++; char id[200]; int k = 0; while (ln[k] && ln[k] != '\t' && ln[k] != '\n' && k < 199) { id[k] = ln[k]; k++; } id[k] = 0; if (!id[0]) continue;
        char c[1024], r[2048]; snprintf(c, sizeof c, "tersave %s %s", id, d8); ctlCmd(c, r, sizeof r);
        if (strncmp(r, "ok", 2)) { wchar_t w[300]; MultiByteToWideChar(CP_UTF8, 0, r, -1, w, 300); w[299] = 0; H->status(w); return; }
        for (char *q = strchr(r, '\t'); q && n < (int)sizeof code - 600; q = strchr(q, '\t')) { q++; char *e = strchr(q, '\t'); int len = e ? (int)(e - q) : (int)strlen(q); n += snprintf(code + n, sizeof code - n, "%.*s\r\n", len, q); }
        cnt++; }
    if (!cnt) { H->status(T(L"ED_TBRNONE")); return; }
    wchar_t w[8192]; int wl = MultiByteToWideChar(CP_UTF8, 0, code, -1, w, 8192);
    if (OpenClipboard(VIEW)) { EmptyClipboard(); HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, wl * sizeof(wchar_t)); if (g) { memcpy(GlobalLock(g), w, wl * sizeof(wchar_t)); GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT, g); } CloseClipboard(); }
    H->log(w); H->status(T(L"ED_TBRSAVED"));
}
static void edCreate(void) {
    ESEL = epAdd(L"STATIC", L"", SS_LEFT | SS_NOPREFIX, 0);
    ETOOL[0] = epAdd(L"BUTTON", T(L"ED_T_MOVE"), BS_PUSHBUTTON, ID_ED_MOVE); ETOOL[1] = epAdd(L"BUTTON", T(L"ED_T_ROT"), BS_PUSHBUTTON, ID_ED_ROT); ETOOL[2] = epAdd(L"BUTTON", T(L"ED_T_SCALE"), BS_PUSHBUTTON, ID_ED_SCALE); ETOOL[3] = epAdd(L"BUTTON", T(L"ED_T_PIVOT"), BS_PUSHBUTTON, ID_ED_PIVOT);
    for (int r = 0; r < 4; r++) { ELBL[r] = epAdd(L"STATIC", T(ELAB[r]), SS_LEFT, 0); for (int k = 0; k < 3; k++) EE[r * 3 + k] = epAdd(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, ID_ED_E0 + r * 3 + k); }
    epAdd(L"BUTTON", T(L"ED_APPLY"), BS_PUSHBUTTON, ID_ED_APPLY);
    epAdd(L"BUTTON", T(L"ED_GOTO"), BS_PUSHBUTTON, ID_ED_GOTO); epAdd(L"BUTTON", T(L"ED_COPY"), BS_PUSHBUTTON, ID_ED_COPY); epAdd(L"BUTTON", T(L"ED_PATCH"), BS_PUSHBUTTON, ID_ED_PATCH); epAdd(L"BUTTON", L"ModelList", BS_PUSHBUTTON, ID_ED_ML);
    EPCD = epAdd(L"BUTTON", T(L"ED_PCD"), BS_AUTOCHECKBOX, ID_ED_PCD);
    ECAM = epAdd(L"BUTTON", T(L"ED_CAM"), BS_AUTOCHECKBOX, ID_ED_CAM); epAdd(L"BUTTON", T(L"ED_CAMOFF"), BS_PUSHBUTTON, ID_ED_CAMOFF);
    static const wchar_t *CL[5] = { L"ED_YAW", L"ED_PITCH", L"ED_DIST", L"ED_FOV", L"ED_AT" };
    for (int i = 0; i < 5; i++) ECAML[i] = epAdd(L"STATIC", T(CL[i]), SS_LEFT, 0);
    for (int i = 0; i < 4; i++) { ETB[i] = epAdd(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS, ID_ED_YAW + i); }
    SendMessageW(ETB[0], TBM_SETRANGE, TRUE, MAKELPARAM(0, 360)); SendMessageW(ETB[1], TBM_SETRANGE, TRUE, MAKELPARAM(0, 178)); SendMessageW(ETB[2], TBM_SETRANGE, TRUE, MAKELPARAM(0, 1000)); SendMessageW(ETB[3], TBM_SETRANGE, TRUE, MAKELPARAM(10, 120));
    for (int k = 0; k < 3; k++) ET[k] = epAdd(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, ID_ED_T0 + k);
    ETBR = epAdd(L"BUTTON", T(L"ED_TBR"), BS_AUTOCHECKBOX, ID_ED_TBR);
    ETBRM = epAdd(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, ID_ED_TBRM);
    static const wchar_t *TM[7] = { L"ED_TBR_RAISE", L"ED_TBR_LOWER", L"ED_TBR_FLAT", L"ED_TBR_SMOOTH", L"ED_TBR_PAINT", L"ED_TBR_CCUT", L"ED_TBR_CFILL" };
    for (int i = 0; i < 7; i++) SendMessageW(ETBRM, CB_ADDSTRING, 0, (LPARAM)T(TM[i])); SendMessageW(ETBRM, CB_SETCURSEL, 0, 0);
    static const wchar_t *TL[3] = { L"ED_TBR_R", L"ED_TBR_S", L"ED_TBR_L" }, *TV[3] = { L"4", L"0.5", L"1" };
    for (int i = 0; i < 3; i++) { ETBRL[i] = epAdd(L"STATIC", T(TL[i]), SS_LEFT, 0); ETBRE[i] = epAdd(L"EDIT", TV[i], ES_AUTOHSCROLL | WS_TABSTOP, ID_ED_TBRE0 + i); }
    ETBRS = epAdd(L"BUTTON", T(L"ED_TBRSAVE"), BS_PUSHBUTTON, ID_ED_TBRSAVE);
}
static void edLayout(int w, int h) {   /* 오른쪽 칸 (편집 중일 때만 보임) */
    int x = w - PW - 8, y = HDRH, cw = PW - 4, i = 0; (void)h;
#define PUT(c, X, Y, W, Hh) MoveWindow(c, X, Y, W, Hh, TRUE)
    PUT(ESEL, x, y, cw, 54); y += 58;
    PUT(EPCD, x, y, cw, 22); y += 26;   /* (0.10.0a) 페이지 좌표 */
    for (int k = 0; k < 4; k++) PUT(ETOOL[k], x + k * (cw / 4), y, cw / 4 - 4, 26); y += 32;
    for (int r = 0; r < 4; r++) { PUT(ELBL[r], x, y + 4, 46, 20); for (int k = 0; k < 3; k++) PUT(EE[r * 3 + k], x + 48 + k * ((cw - 48) / 3), y, (cw - 48) / 3 - 4, 24); y += 28; }
    for (i = 0; i < nEP; i++) if (GetDlgCtrlID(EP[i]) == ID_ED_APPLY) PUT(EP[i], x + cw - 90, y, 86, 26); y += 32;
    for (i = 0; i < nEP; i++) { int id = GetDlgCtrlID(EP[i]); if (id == ID_ED_GOTO) PUT(EP[i], x, y, cw / 2 - 4, 26); else if (id == ID_ED_COPY) PUT(EP[i], x + cw / 2, y, cw / 2 - 4, 26); else if (id == ID_ED_PATCH) PUT(EP[i], x, y + 30, cw / 2 - 4, 26); else if (id == ID_ED_ML) PUT(EP[i], x + cw / 2, y + 30, cw / 2 - 4, 26); }
    y += 68;
    PUT(ECAM, x, y, cw - 100, 24); for (i = 0; i < nEP; i++) if (GetDlgCtrlID(EP[i]) == ID_ED_CAMOFF) PUT(EP[i], x + cw - 96, y, 92, 24); y += 30;
    for (int k = 0; k < 4; k++) { PUT(ECAML[k], x, y + 4, 60, 20); PUT(ETB[k], x + 60, y, cw - 64, 26); y += 30; }
    PUT(ECAML[4], x, y + 4, 60, 20); for (int k = 0; k < 3; k++) PUT(ET[k], x + 60 + k * ((cw - 60) / 3), y, (cw - 60) / 3 - 4, 24); y += 36;
    PUT(ETBR, x, y, cw / 2 - 4, 24); PUT(ETBRM, x + cw / 2, y, cw / 2 - 4, 200); y += 30;   /* (0.10.1) 지형 붓 */
    for (int k = 0; k < 3; k++) { int cx = x + k * (cw / 3); PUT(ETBRL[k], cx, y + 4, 44, 20); PUT(ETBRE[k], cx + 44, y, cw / 3 - 48, 24); } y += 30;
    PUT(ETBRS, x + cw / 2, y, cw / 2 - 4, 26);
#undef PUT
}
static void edShow(int on) { for (int i = 0; i < nEP; i++) ShowWindow(EP[i], on ? SW_SHOW : SW_HIDE); }
static void numW(HWND e, double v) { wchar_t t[40]; _snwprintf(t, 40, L"%g", fabs(v) < 1e-9 ? 0 : round(v * 1e4) / 1e4); t[39] = 0; SetWindowTextW(e, t); }
static double getNum(HWND e, int *ok) { wchar_t t[64]; GetWindowTextW(e, t, 64); wchar_t *z; double v = wcstod(t, &z); while (*z == L' ') z++; if (z == t || *z) *ok = 0; return v; }
static void edTools(void) {   /* 고른 도구 = 눌린 모양 (글 앞에 ●) */
    char r[256]; ctlCmd("state", r, sizeof r); char *f[8]; int n = 0; for (char *q = r; q && n < 8; ) { f[n++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
    const char *tool = n > 2 ? f[2] : "move"; int t = !strcmp(tool, "rot") ? 1 : !strcmp(tool, "scale") ? 2 : !strcmp(tool, "pivot") ? 3 : 0;
    static const wchar_t *K[4] = { L"ED_T_MOVE", L"ED_T_ROT", L"ED_T_SCALE", L"ED_T_PIVOT" };
    for (int k = 0; k < 4; k++) { wchar_t b[64]; _snwprintf(b, 64, k == t ? L"● %ls" : L"%ls", T(K[k])); b[63] = 0; SetWindowTextW(ETOOL[k], b); }
}
static void edRefresh(int force) {   /* 실행기 상태 → 칸 (바뀌었을 때만 · 칸에 글을 넣는 중이면 그 칸은 그대로) */
    char r[512]; if (!ctlCmd("state", r, sizeof r)) return;
    char *f[8]; int n = 0; for (char *q = r; q && n < 8; ) { f[n++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
    if (n < 6) return; int seq = atoi(f[4]); if (!force && seq == EDSEQ) return; EDSEQ = seq;
    snprintf(SEL, sizeof SEL, "%s", f[3]); CAMON = atoi(f[5]); edTools();
    HWND foc = GetFocus(); wchar_t lab[400];
    if (SEL[0]) {
        char q[200], a[1024]; snprintf(q, sizeof q, "info %s", SEL); ctlCmd(q, a, sizeof a);
        char *ln = strchr(a, '\n'); char *g[20]; int m = 0; for (char *z = ln ? ln + 1 : a; z && m < 20; ) { g[m++] = z; z = strchr(z, '\t'); if (z) *z++ = 0; }
        if (m >= 14) {
            snprintf(SELKIND, sizeof SELKIND, "%s", g[1]); snprintf(SELFILE, sizeof SELFILE, "%s", g[11]); SELLINE = atoi(g[12]);
            SELHB = m >= 18 && atoi(g[14]);
            double v[12] = {atof(g[2]), atof(g[3]), atof(g[4]), atof(g[8]), atof(g[9]), atof(g[10]), atof(g[5]), atof(g[6]), atof(g[7]), SELHB ? atof(g[15]) : 0, SELHB ? atof(g[16]) : 0, SELHB ? atof(g[17]) : 0}; memcpy(SV, v, sizeof v);
            int pc = pcdNow(); if (pc) { v[0] = round(PCDM[0] + PCDM[1] * v[0]); v[1] = round(PCDM[2] - PCDM[1] * v[1]); }   /* 페이지 좌표 (정수 px) */
            for (int k = 0; k < 12; k++) if (EE[k] != foc) { if (k >= 9 && !SELHB) SetWindowTextW(EE[k], L""); else numW(EE[k], v[k]); }
            SetWindowTextW(ELBL[0], T(pc ? L"ED_PCDPOS" : L"ED_POS"));
            for (int k = 9; k < 12; k++) EnableWindow(EE[k], SELHB && !(k == 11 && !strcmp(SELKIND, "2d")));
            wchar_t id[128], kd[16], fl[260], gp[128]; MultiByteToWideChar(CP_UTF8, 0, SEL, -1, id, 128); MultiByteToWideChar(CP_UTF8, 0, g[1], -1, kd, 16); MultiByteToWideChar(CP_UTF8, 0, g[11], -1, fl, 260); MultiByteToWideChar(CP_UTF8, 0, g[13], -1, gp, 128);
            _snwprintf(lab, 400, T(L"ED_SEL"), id, !strcmp(g[1], "group") ? T(L"ED_K_GROUP") : !strcmp(g[1], "3d") ? L"3D" : L"2D", fl[0] ? fl : L"-", SELLINE, gp[0] ? gp : L"-"); lab[399] = 0;
        } else { SEL[0] = 0; }
    }
    if (!SEL[0]) { wcsncpy(lab, T(L"ED_NOSEL"), 399); lab[399] = 0; for (int k = 0; k < 12; k++) SetWindowTextW(EE[k], L""); SELHB = 0; }
    SetWindowTextW(ESEL, lab);
    char c[256]; if (ctlCmd("cam get", c, sizeof c) && !strncmp(c, "ok\t", 3)) {
        sscanf(c + 3, "%lf\t%lf\t%lf\t%lf\t%lf\t%lf\t%lf", &CAMV[0], &CAMV[1], &CAMV[2], &CAMV[3], &CAMV[4], &CAMV[5], &CAMV[6]);
        double v[3] = {CAMV[0] - CAMV[3], CAMV[1] - CAMV[4], CAMV[2] - CAMV[5]}, d = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (d < 1e-9) d = 1e-9;
        double yaw = atan2(v[0], v[2]) * 180 / M_PI, pit = asin(v[1] / d) * 180 / M_PI;
        SendMessageW(ETB[0], TBM_SETPOS, TRUE, (LPARAM)(int)round(yaw + 180)); SendMessageW(ETB[1], TBM_SETPOS, TRUE, (LPARAM)(int)round(pit + 89));
        SendMessageW(ETB[2], TBM_SETPOS, TRUE, (LPARAM)(int)round(log(d / 0.5) / log(1000) * 1000)); SendMessageW(ETB[3], TBM_SETPOS, TRUE, (LPARAM)(int)round(CAMV[6]));
        for (int k = 0; k < 3; k++) if (ET[k] != foc) numW(ET[k], CAMV[3 + k]);
        SendMessageW(ECAM, BM_SETCHECK, CAMON ? BST_CHECKED : BST_UNCHECKED, 0);
    }
}
static void edCamSend(void) {   /* 슬라이더 · 바라보는 곳 → 자유 시점 */
    double yaw = ((int)SendMessageW(ETB[0], TBM_GETPOS, 0, 0) - 180) * M_PI / 180, pit = ((int)SendMessageW(ETB[1], TBM_GETPOS, 0, 0) - 89) * M_PI / 180;
    double d = 0.5 * pow(1000, (int)SendMessageW(ETB[2], TBM_GETPOS, 0, 0) / 1000.0), fov = (double)(int)SendMessageW(ETB[3], TBM_GETPOS, 0, 0);
    int ok = 1; double at[3]; for (int k = 0; k < 3; k++) at[k] = getNum(ET[k], &ok); if (!ok) { H->status(T(L"ED_BADNUM")); return; }
    char c[300], r[128]; snprintf(c, sizeof c, "cam on %.6g %.6g %.6g %.6g %.6g %.6g %.6g", at[0] + d * cos(pit) * sin(yaw), at[1] + d * sin(pit), at[2] + d * cos(pit) * cos(yaw), at[0], at[1], at[2], fov);
    ctlCmd(c, r, sizeof r); edRefresh(1);
}
static void edApply(void) {   /* 칸의 값 → 실행 중인 오브젝트 */
    if (!SEL[0]) return; int ok = 1; double v[12]; for (int k = 0; k < 9; k++) v[k] = getNum(EE[k], &ok);
    if (ok && pcdNow()) { v[0] = (v[0] - PCDM[0]) / PCDM[1]; v[1] = (PCDM[2] - v[1]) / PCDM[1]; double px = round(PCDM[0] + PCDM[1] * SV[0]), py = round(PCDM[2] - PCDM[1] * SV[1]);   /* 페이지 px → 게임 좌표 (그대로 둔 칸은 바꾸지 않음) */
        if (fabs(getNum(EE[0], &ok) - px) < 0.5) v[0] = SV[0]; if (fabs(getNum(EE[1], &ok) - py) < 0.5) v[1] = SV[1]; } for (int k = 9; k < 12; k++) v[k] = SELHB && IsWindowEnabled(EE[k]) ? getNum(EE[k], &ok) : SV[k]; if (!ok) { H->status(T(L"ED_BADNUM")); return; }
    static const char *W[4] = {"pos", "rot", "scale", "cml"}; char c[300], r[300]; wchar_t er[300] = L"";
    for (int i = 0; i < 4; i++) { if (i == 3 && !SELHB) continue; if (i == 2 && !strcmp(SELKIND, "group")) continue; if (fabs(v[i * 3] - SV[i * 3]) + fabs(v[i * 3 + 1] - SV[i * 3 + 1]) + fabs(v[i * 3 + 2] - SV[i * 3 + 2]) < 1e-12) continue;
        snprintf(c, sizeof c, "set %s %s %.9g %.9g %.9g", SEL, W[i], v[i * 3], v[i * 3 + 1], v[i * 3 + 2]); ctlCmd(c, r, sizeof r);
        if (!strncmp(r, "err ", 4)) MultiByteToWideChar(CP_UTF8, 0, r + 4, -1, er, 300); }
    if (er[0]) H->status(er); edRefresh(1);
}
static int edAbs(wchar_t *o) {   /* 만든 파일의 전체 경로 */
    const wchar_t *pj = H->project(); if (!SELFILE[0] || !pj || !*pj) return 0;
    wchar_t f[260]; MultiByteToWideChar(CP_UTF8, 0, SELFILE, -1, f, 260); f[259] = 0; for (wchar_t *z = f; *z; z++) if (*z == L'/') *z = L'\\';
    if (f[1] == L':' || f[0] == L'\\') wcsncpy(o, f, MAX_PATH - 1); else _snwprintf(o, MAX_PATH, L"%ls\\%ls", pj, f); o[MAX_PATH - 1] = 0; return exists(o);
}
static int lineStart(const wchar_t *t, int line) { int p = 0, l = 1; while (t[p] && l < line) { if (t[p] == L'\r' && t[p + 1] == L'\n') p++; if (t[p] == L'\n' || t[p] == L'\r') l++; p++; } return p; }
static int lineEnd(const wchar_t *t, int p) { while (t[p] && t[p] != L'\n' && t[p] != L'\r') p++; return p; }
static int edLine(const wchar_t *t) {   /* 만든 줄 — 기록된 줄에 "id" 가 없으면 (코드를 고쳐 줄이 밀림) 가장 가까운, "id" 를 만드는 줄 (setXxx(… "id" · as ("id")) */
    wchar_t idq[140], asq[150]; { wchar_t id[128]; MultiByteToWideChar(CP_UTF8, 0, SEL, -1, id, 128); _snwprintf(idq, 140, L"\"%ls\"", id); idq[139] = 0; _snwprintf(asq, 150, L"as (%ls)", idq); asq[149] = 0; }
    int a = lineStart(t, SELLINE), b = lineEnd(t, a); const wchar_t *f = wcsstr(t + a, idq); if (f && f < t + b && t[a]) return SELLINE;
    int best = 0, bd = 1 << 30;
    for (int ln = 1, p = 0; t[p] || p == 0; ln++) {
        int e = lineEnd(t, p); const wchar_t *g = wcsstr(t + p, idq); const wchar_t *as = wcsstr(t + p, asq);
        if (g && g < t + e) { int mk = (as && as < t + e); if (!mk) { const wchar_t *d = wcsstr(t + p, L".set"); mk = d && d < g; static const wchar_t *NO[] = {L".setModelPos(", L".setRotation(", L".setModelScale(", L".setObjPos(", L".setObjScale(", L".setCenter("}; for (int z = 0; z < 6 && mk; z++) { const wchar_t *x = wcsstr(t + p, NO[z]); if (x && x < t + e) mk = 0; } }
            if (mk && abs(ln - SELLINE) < bd) { bd = abs(ln - SELLINE); best = ln; } }
        if (!t[e]) break; p = e + ((t[e] == L'\r' && t[e + 1] == L'\n') ? 2 : 1);
    }
    return best;
}
static int edGoto(void) {   /* 만든 줄을 편집기에 */
    wchar_t p[MAX_PATH]; if (!SEL[0] || !edAbs(p)) { H->status(T(L"ED_NOFILE")); return 0; }
    if (!H->open(p)) return 0; wchar_t *t = H->text(); if (!t) return 0;
    int ln = edLine(t); if (!ln) { H->free(t); H->status(T(L"ED_NOFILE")); return 0; } SELLINE = ln;
    int a = lineStart(t, SELLINE), b = lineEnd(t, a); H->free(t); H->select(a, b); SetFocus(H->edit); return 1;
}
static void edAlias(const char *lib, const char *def, char *o, int on) {   /* Use <lib> call <별칭>; (만든 파일에서) */
    snprintf(o, on, "%s", def); wchar_t p[MAX_PATH]; if (!edAbs(p)) return; char *s = readA(p, NULL); if (!s) return;
    char pat[64]; snprintf(pat, sizeof pat, "Use %s call ", lib); char *q = strstr(s, pat);
    if (q) { q += strlen(pat); int i = 0; while (i < on - 1 && (isalnum((unsigned char)q[i]) || q[i] == '_')) { o[i] = q[i]; i++; } if (i) o[i] = 0; }
    free(s);
}
static int edCenter(char *o, int on) {   /* 피벗 (3D) = jook.setCenter 줄 · 0 이면 없음 */
    if (!SELHB || !strcmp(SELKIND, "2d") || fabs(SV[9]) + fabs(SV[10]) + fabs(SV[11]) < 1e-9) return 0; char a[40]; edAlias("jook", "jook", a, sizeof a);
    return snprintf(o, on, "%s.setCenter(\"%s\", [%g, %g, %g]);\r\n", a, SEL, SV[9], SV[10], SV[11]);
}
static int edCode(char *o, int on) {   /* 지금 값을 줄 코드로 */
    if (!SEL[0]) return 0; char a[40]; double *v = SV; int n = 0;
    if (!strcmp(SELKIND, "2d")) {
        char d2[40]; edAlias("DisPlayer", "", d2, sizeof d2); if (!d2[0]) edAlias("obJector", "dis", d2, sizeof d2); snprintf(a, sizeof a, "%s", d2);
        n += snprintf(o + n, on - n, "%s.setObjPos(\"%s\", [%g, %g]);\r\n%s.setObjScale(\"%s\", [%g, %g]);\r\n", a, SEL, v[0], v[1], a, SEL, v[6], v[7]);
        if (fabs(v[5]) > 1e-9) n += snprintf(o + n, on - n, "// %s: %g°\r\n", "angle", v[5]);
        if (SELHB && fabs(v[9]) + fabs(v[10]) > 1e-9) { edAlias("colliders", "col", a, sizeof a); n += snprintf(o + n, on - n, "%s.setCenter(\"%s\", [%g, %g]);\r\n", a, SEL, v[9], v[10]); }
        return n;
    }
    edAlias("obJector", "oje", a, sizeof a);
    n += snprintf(o + n, on - n, "%s.setModelPos(\"%s\", [%g, %g, %g]);\r\n%s.setRotation(\"%s\", [%g, %g, %g]);\r\n", a, SEL, v[0], v[1], v[2], a, SEL, v[3], v[4], v[5]);
    if (strcmp(SELKIND, "group")) n += snprintf(o + n, on - n, "%s.setModelScale(\"%s\", [%g, %g, %g]);\r\n", a, SEL, v[6], v[7], v[8]);
    n += edCenter(o + n, on - n);
    return n;
}
static void edCopy(void) {
    char c[1024]; int n = edCode(c, sizeof c); if (!n) return;
    wchar_t w[1024]; int L = MultiByteToWideChar(CP_UTF8, 0, c, -1, w, 1024);
    if (OpenClipboard(VIEW)) { EmptyClipboard(); HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, L * sizeof(wchar_t)); if (g) { memcpy(GlobalLock(g), w, L * sizeof(wchar_t)); GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT, g); } CloseClipboard(); }
    H->status(T(L"ED_COPIED"));
}
/* 「코드에 적용」: 만든 줄이 setCube · setSphere ([숫자…] 꼴) 면 그 칸을 바꿈 · 같은 id 의 jook.setBox · setBall 의 위치도 · 돌림은 바로 아래 setRotation 줄 (없으면 넣음)
 *   그 밖 (묶음 · 모델 · 2D …) = 만든 줄 바로 아래에 「코드로 복사」 의 줄을 넣음 (이미 있으면 바꿈) · 되돌리기 한 번 */
static int brNum(const wchar_t *t, int p, int *e) {   /* t[p] = '[' 이고 안이 숫자 · 쉼표 뿐이면 1 · *e = ']' 다음 */
    if (t[p] != L'[') return 0; int q = p + 1; while (t[q] && t[q] != L']') { if (!wcschr(L"0123456789.-+eE, \t", t[q])) return 0; q++; } if (t[q] != L']') return 0; *e = q + 1; return 1;
}
static void edPatch(void) {
    if (!SEL[0]) return; if (!edGoto()) return;
    wchar_t *t = H->text(); if (!t) return; size_t L = wcslen(t);
    wchar_t *o = malloc((L + 4096) * sizeof(wchar_t)); size_t on = 0;
    wchar_t idq[140]; { wchar_t id[128]; MultiByteToWideChar(CP_UTF8, 0, SEL, -1, id, 128); _snwprintf(idq, 140, L"\"%ls\"", id); idq[139] = 0; }
    double *v = SV; int a0 = lineStart(t, SELLINE), a1 = lineEnd(t, a0), changed = 0, simple = 0;
    simple = 0; { wchar_t kd[16]; MultiByteToWideChar(CP_UTF8, 0, SELKIND, -1, kd, 16); if (!wcscmp(kd, L"3d")) { const wchar_t *f = wcsstr(t + a0, idq); int p = a0; while (p < a1 && t[p] != L'(') p++; if (f && f < t + a1 && p < a1) { wchar_t hd[80]; int hn = p - a0 < 79 ? p - a0 : 79; wcsncpy(hd, t + a0, hn); hd[hn] = 0; simple = wcsstr(hd, L".setCube") ? 1 : wcsstr(hd, L".setSphere") ? 2 : 0; } } }
    for (int ln = 1, p = 0; p <= (int)L; ln++) {   /* 줄마다 복사 · 고칠 줄은 바꿔 씀 */
        int e = lineEnd(t, p), nl = e; if (t[nl] == L'\r' && t[nl + 1] == L'\n') nl += 2; else if (t[nl]) nl++;
        int done = 0;
        if (simple) {
            const wchar_t *f = wcsstr(t + p, idq); int has = f && f < t + e; wchar_t hd[80] = L""; int q = p; while (q < e && t[q] != L'(') q++; if (q < e) { int hn = q - p < 79 ? q - p : 79; wcsncpy(hd, t + p, hn); hd[hn] = 0; }
            int kind = !has ? 0 : wcsstr(hd, L".setCube") ? 1 : wcsstr(hd, L".setSphere") ? 2 : wcsstr(hd, L".setBox") ? 3 : wcsstr(hd, L".setBall") ? 4 : 0;
            int b1, b2; q++; while (q < e && t[q] == L' ') q++;
            if (kind && brNum(t, q, &b1)) {
                wchar_t nb[200]; wmemcpy(o + on, t + p, q - p); on += q - p;
                _snwprintf(nb, 200, L"[%g, %g, %g]", v[0], v[1], v[2]); nb[199] = 0; wcscpy(o + on, nb); on += wcslen(nb);
                int r = b1; while (r < e && (t[r] == L',' || t[r] == L' ')) { o[on++] = t[r]; r++; }
                if ((kind == 1 || kind == 3) && brNum(t, r, &b2)) { _snwprintf(nb, 200, L"[%g, %g, %g]", v[6], v[7], v[8]); nb[199] = 0; wcscpy(o + on, nb); on += wcslen(nb); r = b2; }
                else if (kind == 2 && brNum(t, r, &b2) && fabs(v[6] - v[7]) < 1e-9 && fabs(v[7] - v[8]) < 1e-9) { _snwprintf(nb, 200, L"[%g]", v[6]); nb[199] = 0; wcscpy(o + on, nb); on += wcslen(nb); r = b2; }
                wmemcpy(o + on, t + r, nl - r); on += nl - r; done = 1; changed++;
            }
        }
        if (!done) { wmemcpy(o + on, t + p, nl - p); on += nl - p; }
        if (ln == SELLINE) {   /* 만든 줄 바로 아래: setRotation (simple) · 「코드로 복사」 줄들 (그 밖) — 이미 있던 같은 줄은 건너뜀 */
            char c[1024]; int cn = 0;
            if (simple) { char a[40]; edAlias("obJector", "oje", a, sizeof a); if (fabs(v[3]) + fabs(v[4]) + fabs(v[5]) > 1e-9) cn = snprintf(c, sizeof c, "%s.setRotation(\"%s\", [%g, %g, %g]);\r\n", a, SEL, v[3], v[4], v[5]); else c[0] = 0; cn += edCenter(c + cn, (int)sizeof c - cn); }
            else cn = edCode(c, sizeof c);
            int ind = 0; while (t[p + ind] == L' ' || t[p + ind] == L'\t') ind++;
            int q = nl;   /* 아래에 이미 있는 같은 줄 (setModelPos · setRotation · setModelScale · setObjPos · setObjScale ("id" …)) 은 지움 */
            for (;;) { int qe = lineEnd(t, q), qn = qe; if (t[qn] == L'\r' && t[qn + 1] == L'\n') qn += 2; else if (t[qn]) qn++; if (qe == q) break;
                const wchar_t *f = wcsstr(t + q, idq); if (!(f && f < t + qe)) break; int hit = 0; static const wchar_t *KS[] = {L".setModelPos(", L".setRotation(", L".setModelScale(", L".setObjPos(", L".setObjScale(", L".setCenter("};
                for (int z = 0; z < 6; z++) { const wchar_t *g = wcsstr(t + q, KS[z]); if (g && g < f) hit = 1; } if (!hit) break; q = qn; }
            if (cn) { wchar_t w[1024]; MultiByteToWideChar(CP_UTF8, 0, c, -1, w, 1024); w[1023] = 0;
                if (nl == e) { o[on++] = L'\r'; o[on++] = L'\n'; }
                for (wchar_t *z = w; *z; ) { wmemcpy(o + on, t + p, ind); on += ind; wchar_t *ze = wcsstr(z, L"\r\n"); size_t zl = ze ? (size_t)(ze - z + 2) : wcslen(z); wmemcpy(o + on, z, zl); on += zl; z += zl; }
                changed++; }
            if (q != nl) changed++;
            nl = q;
        }
        if (nl <= p) break; p = nl;
    }
    o[on] = 0;
    if (changed) { H->setText(o); wchar_t *t2 = H->text(); if (t2) { int a = lineStart(t2, SELLINE); H->select(a, lineEnd(t2, a)); H->free(t2); } H->status(T(L"ED_PATCHED")); }
    free(o); H->free(t);
}
static void edModelList(void) {   /* 고른 3D 오브젝트 · 묶음을 ModelList 플러그인으로 (그 DLL 의 modellist_open) */
    if (!SEL[0]) { H->status(T(L"ED_NOSEL")); return; }
    typedef int (*OpenFn)(const char *, const wchar_t *);
    HMODULE m = H->plugin ? H->plugin(L"modellist") : NULL; OpenFn fn = m ? (OpenFn)(void *)GetProcAddress(m, "modellist_open") : NULL;
    if (!fn) { H->status(T(L"ED_NOML")); return; }
    static char buf[32768]; char c[200]; snprintf(c, sizeof c, "model %s", SEL);
    if (!ctlCmd(c, buf, sizeof buf)) { H->status(T(L"NOT_RUNNING")); return; }
    if (!strncmp(buf, "err ", 4)) { wchar_t w[300]; MultiByteToWideChar(CP_UTF8, 0, buf + 4, -1, w, 300); w[299] = 0; H->status(w); return; }
    wchar_t id[128]; MultiByteToWideChar(CP_UTF8, 0, SEL, -1, id, 128); id[127] = 0;
    if (!fn(buf, id)) H->status(T(L"ED_NOML"));
}
static void edToggle(void) {
    if (!EXPON) return;
    if (!EDIT && !live()) { H->status(T(L"NOT_RUNNING")); return; }
    EDIT = !EDIT; char r[64];
    if (EDIT) { CT->pause = 1; ctlCmd("edit on", r, sizeof r); EDSEQ = -1; edRefresh(1); }
    else { ctlCmd("edit off", r, sizeof r); ctlCmd("outline", r, sizeof r); ctlCmd("terbrush off", r, sizeof r); if (ETBR) SendMessageW(ETBR, BM_SETCHECK, BST_UNCHECKED, 0); }
    edShow(EDIT); SetWindowTextW(BT[6], EDIT ? T(L"ED_DONE") : T(L"BTN_EDIT"));
    { RECT rc; GetClientRect(VIEW, &rc); layoutBtns(rc.right); InvalidateRect(VIEW, NULL, TRUE); }
    H->status(EDIT ? T(L"ED_ON") : T(L"ED_OFF"));
}
/* ---- (0.9.7a) 시점 슬라이더 · 전체화면 · 오브젝트 창 ---- */
static void seekRunNow(void) {   /* 앞 실행이 끝난 뒤: 입력 = 처음부터 그 시각까지의 매크로 입력만 (timeline.txt 에서 잘라 · 손으로 한 입력은 버림) · 파일 = 처음 상태 (session\base) */
    wchar_t a[MAX_PATH], b[MAX_PATH]; DWORD n = 0;
    rp(a, L"session\\timeline.txt"); char *t = readA(a, &n); size_t L = 0; char *o = malloc((t ? n : 0) + 1); if (!o) { free(t); return; }
    for (char *q = t; q && *q; ) { char *e = strchr(q, '\n'); size_t ln = e ? (size_t)(e - q + 1) : strlen(q); const char *sp = strchr(q, ' '); int mac = sp && (sp[1] == 'D' || sp[1] == 'U');   /* 사용자: 매크로가 아닌 입력은 씹음 (그 시각까지 입력 없이 빨리 감기) */
        if (mac && atof(q) <= SEEKMS + 0.05) { memcpy(o + L, q, ln); L += ln; } q += ln; }
    o[L] = 0; free(t);
    rp(b, L"session\\seek.txt"); writeA(b, o, (DWORD)L); rp(b, L"session\\rec.txt"); writeA(b, o, (DWORD)L); free(o);   /* 이어서 기록 · 지점 저장도 그 시각까지의 입력에서 */
    rp(a, L"session\\seekwork"); delTree(a); rp(b, L"session\\base"); if (exists(b)) copyTree(b, a); else mkdirs(a);
    SEEKGO = 1;
    if (!H->run()) { SEEKGO = 0; if (RETRYSN < 12) { RETRYSEEK = 1; RETRYSN++; SetTimer(VIEW, 6, 250, NULL); return; } RETRYSN = 0; H->status(T(L"RUN_FAIL")); return; }
    RETRYSN = 0; PENDSEEK = 0;
    wchar_t m[120]; _snwprintf(m, 120, T(L"TS_GOING"), SEEKMS / 1000.0); m[119] = 0; H->status(m);
}
static void seekTo(int ms) {   /* 사용자: 「1 로 하되 매우 빠르게」 = 처음부터 그 시각까지 다시 (실행기가 기다리지 않고 빨리 감음) 한 뒤 멈춤 */
    if (!EXPON || !projRoot()) return;
    if (!RUNNING && !PENDSEEK) { H->status(T(L"NOT_RUNNING")); return; }
    if (live() && CT->replaying) { H->status(T(L"PT_REPLAYING")); return; }
    if (PENDSEEK || RETRYSEEK) return;
    if (ms < 0) ms = 0; if (ms > TMAXMS) ms = TMAXMS;
    if (!TLON) { wchar_t a[MAX_PATH], b[MAX_PATH]; rp(a, L"session\\rec.txt"); rp(b, L"session\\timeline.txt"); CopyFileW(a, b, FALSE); TLON = 1; }   /* 지금까지의 입력 전부 (뒤로 갔다가 다시 앞으로 갈 수 있게) */
    SEEKMS = ms;
    { wchar_t lg[160]; _snwprintf(lg, 160, L"[Emulator] %ls", T(L"TS_LOG")); lg[159] = 0; wchar_t l2[200]; _snwprintf(l2, 200, lg, ms / 1000.0); l2[199] = 0; H->log(l2); }
    if (H->running()) { PENDSEEK = 1; PENDSN = 0; H->stop(); SetTimer(VIEW, 5, 40, NULL); return; }
    seekRunNow();
}
static void tsTicks(void) {
    if (!TSL || NMT == NMTSHOWN) return; NMTSHOWN = NMT;
    SendMessageW(TSL, TBM_CLEARTICS, TRUE, 0); for (int i = 0; i < NMT; i++) SendMessageW(TSL, TBM_SETTIC, 0, (LPARAM)(int)(MTICK[i] / 100));
}
static void tsTick(void) {   /* 0.2초마다: 슬라이더 = 지금 게임 시각 · 끝 = 이 실행에서 간 가장 늦은 시각 (시점을 옮긴 뒤 멈춰 있는 동안은 원래 끝 그대로) */
    if (!TSL) return;
    int on = live() && !CT->replaying; EnableWindow(TSL, on); EnableWindow(TSEC, on);
    if (!live()) return;
    int vt = (int)CT->vt;
    if (!CT->replaying) {
        if (TLON && !CT->pause && CT->frames > 2) { TLON = 0; TMAXMS = vt; int w = 0; for (int i = 0; i < NMT; i++) if (MTICK[i] <= vt) MTICK[w++] = MTICK[i]; NMT = w; NMTSHOWN = -1; }   /* 그 시각에서 다시 갔음 = 뒤 기록은 버림 */
        if (!TLON && vt > TMAXMS) TMAXMS = vt;
    }
    if (!TDRAG) { SendMessageW(TSL, TBM_SETRANGEMAX, TRUE, TMAXMS / 100); SendMessageW(TSL, TBM_SETPOS, TRUE, vt / 100); }
    if (GetFocus() != TSEC && !TDRAG) { wchar_t t[32]; _snwprintf(t, 32, L"%.1f", vt / 1000.0); t[31] = 0; wchar_t o[32]; GetWindowTextW(TSEC, o, 32); if (wcscmp(o, t)) SetWindowTextW(TSEC, t); }
    { wchar_t t[64]; _snwprintf(t, 64, T(L"TS_TOTAL"), TMAXMS / 1000.0); t[63] = 0; wchar_t o[64]; GetWindowTextW(TTOT, o, 64); if (wcscmp(o, t)) SetWindowTextW(TTOT, t); }
    tsTicks();
}
static int FREEC;   /* (0.9.8) 카메라 벗어남 */
static void freeLabel(int on) { FREEC = on; if (BT[8]) SetWindowTextW(BT[8], T(on ? L"BTN_CAMFIT" : L"BTN_CAMFREE")); }
static void freeToggle(void) {   /* 카메라 벗어나기: 게임 카메라를 떠나 자유 시점 (왼쪽 끌기 돌리기 · 가운데 끌기 옮기기 · 휠 가까이) · 게임 카메라 = 카메라 아이콘 + 그 키프레임 길 / 카메라 맞추기 = 게임 카메라로 */
    if (!live()) { H->status(T(L"NOT_RUNNING")); return; }
    char r[128]; if (!ctlCmd(FREEC ? "cam off" : "cam free", r, sizeof r) || strncmp(r, "ok", 2)) { H->status(T(L"ED_CAMFAIL")); return; }
    freeLabel(!FREEC); H->status(T(FREEC ? L"ST_CAMFREE" : L"ST_CAMFIT")); if (EDIT) edRefresh(1); SetFocus(VIEW);
}
static void fullToggle(void) {   /* 전체화면: Dev. 의 칸을 숨기고 이 탭만 (다시 누르거나 Esc) */
    static const int P[] = { JDH_PANE_TOOLBAR, JDH_PANE_STRIP, JDH_PANE_PROJECT, JDH_PANE_TABS, JDH_PANE_LOG, JDH_PANE_STATUS, JDH_PANE_RIGHT };
    static WINDOWPLACEMENT wp0; static int had;
    if (!H->hide) return; FULL = !FULL;
    if (FULL && !IsWindowVisible(VIEW)) H->tabOpen(VIEW, 1);   /* Emulator 탭을 띄운 채 */
    if (FULL) { wp0.length = sizeof wp0; had = GetWindowPlacement(H->main, &wp0); ShowWindow(H->main, SW_MAXIMIZE); }   /* 창도 화면 가득 (끝내면 원래 크기 · 자리) */
    for (int i = 0; i < (int)(sizeof P / sizeof *P); i++) H->hide(P[i], FULL);
    if (!FULL && had) { SetWindowPlacement(H->main, &wp0); had = 0; }
    SetFocus(VIEW);
    SetWindowTextW(BT[7], FULL ? T(L"BTN_UNFULL") : T(L"BTN_FULL")); H->status(FULL ? T(L"FULL_ON") : T(L"FULL_OFF"));
}
/* ModelList 로 (그것만) — 오버레이의 ◇ 단추 · 오브젝트 창 */
static void mlOpen(const char *id) {
    typedef int (*OpenFn)(const char *, const wchar_t *); typedef int (*OnlyFn)(int);
    HMODULE m = H->plugin ? H->plugin(L"modellist") : NULL; OpenFn fn = m ? (OpenFn)(void *)GetProcAddress(m, "modellist_open") : NULL; OnlyFn only = m ? (OnlyFn)(void *)GetProcAddress(m, "modellist_only") : NULL;
    if (!fn) { H->status(T(L"ED_NOML")); return; }
    static char buf[32768]; char c[200]; snprintf(c, sizeof c, "model %s", id);
    if (!ctlCmd(c, buf, sizeof buf)) { H->status(T(L"NOT_RUNNING")); return; }
    if (!strncmp(buf, "err ", 4)) { wchar_t w[300]; MultiByteToWideChar(CP_UTF8, 0, buf + 4, -1, w, 300); w[299] = 0; H->status(w); return; }
    wchar_t wid[128]; MultiByteToWideChar(CP_UTF8, 0, id, -1, wid, 128); wid[127] = 0;
    if (fn(buf, wid) && only) only(1);
}
static void mlPoll(void) {   /* 오버레이의 ModelList 단추 (실행기의 요청 횟수가 늘면) */
    char r[512]; if (!ctlCmd("state", r, sizeof r)) return;
    char *f[12]; int n = 0; for (char *q = r; q && n < 12; ) { f[n++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
    if (n < 8) return; int k = atoi(f[7]);
    if (MLSEEN < 0) { MLSEEN = k; return; }
    if (k != MLSEEN) { MLSEEN = k; if (f[3][0]) mlOpen(f[3]); }
}
/* 오브젝트 창: 실행기 「list」 → 트리 (묶음 아래 부분) · 누르면 그것과 하위를 빛냄 (마크 발광처럼) + ModelList 에 그것만 */
static void objAdd(char **ln, int n, const char *par, HTREEITEM ph, int depth) {
    for (int i = 0; i < n && NOID < 4096; i++) {
        char *f[16]; int m = 0; char tmp[600]; snprintf(tmp, sizeof tmp, "%s", ln[i]); for (char *q = tmp; q && m < 16; ) { f[m++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
        if (m < 14 || strcmp(f[13], par)) continue;
        wchar_t t[300], id[200]; MultiByteToWideChar(CP_UTF8, 0, f[0], -1, id, 200); id[199] = 0;
        _snwprintf(t, 300, L"%ls   %ls", id, !strcmp(f[1], "group") ? T(L"OBJ_GROUP") : !strcmp(f[1], "3d") ? L"3D" : L"2D"); t[299] = 0;
        TVINSERTSTRUCTW is; ZeroMemory(&is, sizeof is); is.hParent = ph; is.hInsertAfter = TVI_LAST; is.item.mask = TVIF_TEXT | TVIF_PARAM; is.item.pszText = t; is.item.lParam = NOID;
        OIDS[NOID++] = _strdup(f[0]);
        HTREEITEM h = (HTREEITEM)SendMessageW(OTREE, TVM_INSERTITEMW, 0, (LPARAM)&is);
        if (!strcmp(f[1], "group") && depth < 16) { objAdd(ln, n, f[0], h, depth + 1); SendMessageW(OTREE, TVM_EXPAND, TVE_EXPAND, (LPARAM)h); }
    }
}
static void objRefresh(int force) {
    if (!OTREE || !live() || CT->replaying) return;
    static char buf[32768]; if (!ctlCmd("list", buf, sizeof buf) || strncmp(buf, "ok", 2)) return;
    unsigned hs = 2166136261u;   /* 이름 · 종류 · 든 묶음만 셈 (위치가 바뀌어도 트리를 다시 만들지 않음) */
    for (char *q = buf; *q; ) {
        char *e = strchr(q, '\n'), *end = e ? e : q + strlen(q); int col = 0;
        for (char *z = q; z < end; z++) { if (*z == '\t') col++; if (col < 2 || col == 13) hs = (hs ^ (unsigned char)*z) * 16777619u; }
        hs = (hs ^ 10u) * 16777619u; q = e ? e + 1 : end;
    }
    if (!force && hs == OHASH) return; OHASH = hs;
    SendMessageW(OTREE, WM_SETREDRAW, FALSE, 0); TreeView_DeleteAllItems(OTREE); for (int i = 0; i < NOID; i++) free(OIDS[i]); NOID = 0;
    static char *ln[4096]; int n = 0; for (char *q = strchr(buf, '\n'); q && n < 4096; ) { q++; ln[n++] = q; q = strchr(q, '\n'); if (q) *q = 0; }
    objAdd(ln, n, "", TVI_ROOT, 0);
    SendMessageW(OTREE, WM_SETREDRAW, TRUE, 0); InvalidateRect(OTREE, NULL, TRUE);
}
static void objPick(const char *id) {   /* 그것과 하위를 빛냄 · ModelList 에 그것만 (3D 만) */
    char c[200], r[64]; snprintf(c, sizeof c, "glow %s", id); ctlCmd(c, r, sizeof r);
    snprintf(c, sizeof c, "info %s", id); char a[1024]; ctlCmd(c, a, sizeof a);
    if (strstr(a, "\t3d\t") || strstr(a, "\tgroup\t")) mlOpen(id);
    wchar_t w[200]; MultiByteToWideChar(CP_UTF8, 0, id, -1, w, 200); w[199] = 0; wchar_t m[300]; _snwprintf(m, 300, T(L"OBJ_GLOW"), w); m[299] = 0; H->status(m);
}
static LRESULT CALLBACK ObjProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE: { int w = LOWORD(lp), hh = HIWORD(lp); if (OCLR) MoveWindow(OCLR, 6, 4, w - 12 > 40 ? w - 12 : 40, 24, TRUE); if (OTREE) MoveWindow(OTREE, 0, 32, w, hh > 32 ? hh - 32 : 1, TRUE); return 0; }
    case WM_COMMAND: if (LOWORD(wp) == ID_OBJ_CLR) { char r[64]; ctlCmd("glow", r, sizeof r); if (OTREE) TreeView_SelectItem(OTREE, NULL); H->status(T(L"OBJ_GLOWOFF")); return 0; } break;
    case WM_NOTIFY: { NMHDR *nh = (NMHDR *)lp;
        if (nh->hwndFrom == OTREE && (nh->code == TVN_SELCHANGEDW || nh->code == TVN_SELCHANGEDA)) { NMTREEVIEWW *tv = (NMTREEVIEWW *)lp; if (tv->action != TVC_UNKNOWN && tv->itemNew.lParam >= 0 && tv->itemNew.lParam < NOID) objPick(OIDS[tv->itemNew.lParam]); return 0; }
        break; }
    }
    return CallWindowProcW(OLDOBJ, h, msg, wp, lp);
}
static void objCreate(void) {
    if (!EXPON || !JDH_HAS_BELOW(H) || !H->below) return;
    OBJW = H->below(T(L"OBJ_TITLE")); if (!OBJW) return;
    HINSTANCE hi = GetModuleHandleW(NULL);
    OCLR = CreateWindowExW(0, L"BUTTON", T(L"OBJ_CLEAR"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 6, 4, 100, 24, OBJW, (HMENU)(INT_PTR)ID_OBJ_CLR, hi, NULL); SendMessageW(OCLR, WM_SETFONT, (WPARAM)FONT, TRUE);
    OTREE = CreateWindowExW(0, WC_TREEVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS, 0, 32, 100, 100, OBJW, (HMENU)(INT_PTR)ID_OBJ_TREE, hi, NULL);
    SendMessageW(OTREE, WM_SETFONT, (WPARAM)FONT, TRUE);
    SendMessageW(OTREE, TVM_SETBKCOLOR, 0, (LPARAM)H->color(JDH_C_PANEL)); SendMessageW(OTREE, TVM_SETTEXTCOLOR, 0, (LPARAM)H->color(JDH_C_TEXT)); SendMessageW(OTREE, TVM_SETLINECOLOR, 0, (LPARAM)H->color(JDH_C_DIM));
    OLDOBJ = (WNDPROC)SetWindowLongPtrW(OBJW, GWLP_WNDPROC, (LONG_PTR)ObjProc);
}
/* ---- 탭 창 ---- */
static const wchar_t *BTXT[NBTN] = { L"BTN_RESHOOT", L"BTN_PTSAVE", L"BTN_PTLOAD", L"BTN_MACRO", L"PAUSE", L"BTN_SPEED1", L"BTN_EDIT", L"BTN_FULL", L"BTN_CAMFREE" };   /* 언어 파일의 키 */
static const int BID[NBTN] = { ID_EMU_AGAIN, ID_EMU_SAVEPT, ID_EMU_LOADPT, ID_EMU_MACRO, ID_EMU_PAUSE, ID_EMU_SPEED, ID_EMU_EDIT, ID_EMU_FULL, ID_EMU_FREE };
static void layoutBtns(int w) {   /* 오른쪽부터: 다시 찍기 · 지점 불러오기 · 지점 저장 · 매크로 생성 · 일시 정지 (사용자: 매크로 생성 옆에 지점 저장 · 지점 불러오기) */
    static const int ord[NBTN] = { 0, 2, 1, 3, 4, 5, 6, 7, 8 }; int x = w - 12;   /* 배속 = 일시 정지 왼쪽 · 편집 (0.9.6b) = 배속 왼쪽 · 전체화면 (0.9.7a) = 편집 왼쪽 */
    int need = 0, nb = 0; for (int i = 0; i < NBTN; i++) { int k = ord[i]; if (k >= 6 && !EXPON) continue; if (k >= 7) continue; need += (k == 2 ? 108 : 92) + 6; nb++; }   /* 「전체화면」 (7) 은 시점 줄 오른쪽 끝 */
    double sc = 1; int room = w - 12 - 140; if (need > room && need > 0) { sc = (double)room / need; if (sc < 0.7) sc = 0.7; }   /* (0.9.7a) 좁으면 단추를 줄여 머리 글 · 맨 왼쪽 단추가 잘리지 않게 */
    for (int i = 0; i < NBTN; i++) { int k = ord[i], bw = (int)((k == 2 ? 108 : 92) * sc); if (k >= 6 && !EXPON) continue; if (k >= 7) continue; x -= bw; if (BT[k]) MoveWindow(BT[k], x, 10, bw, 30, TRUE); x -= 6; }
    BTNL = x;
    int fw = EXPON && BT[7] ? 92 : 0; if (fw) MoveWindow(BT[7], w - 12 - fw, 50, fw, 28, TRUE);
    if (fw && BT[8]) { MoveWindow(BT[8], w - 12 - fw - 6 - 120, 50, 120, 28, TRUE); fw += 6 + 120; }   /* (0.9.8) 카메라 벗어나기 / 맞추기 = 전체화면 왼쪽 */
    if (TSL) { int tw = w - 12 - 12 - 76 - 6 - 110 - 60 - (fw ? fw + 8 : 0); if (tw < 60) tw = 60; MoveWindow(TSL, 12 + 60, 50, tw, 28, TRUE); MoveWindow(TSEC, 12 + 60 + tw + 6, 52, 76, 24, TRUE); MoveWindow(TTOT, 12 + 60 + tw + 6 + 80, 52, 110, 24, TRUE); }
    if (SCREEN) { RECT r; GetClientRect(VIEW, &r); int hy = HDRH, aw = r.right - 24 - (EDIT ? PW + 8 : 0), ah = r.bottom - hy - 12 > 10 ? r.bottom - hy - 12 : 10; if (aw < 10) aw = 10;
        if (nEP) edLayout(r.right, r.bottom);
        if (RESW > 0 && RESH > 0) MoveWindow(SCREEN, 12 + (aw > RESW ? (aw - RESW) / 2 : 0), hy + (ah > RESH ? (ah - RESH) / 2 : 0), RESW, RESH, TRUE);   /* 정한 해상도 (가운데) */
        else MoveWindow(SCREEN, 12, hy, aw, ah, TRUE); }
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
    int bx = BTNL - 8;
    RECT tr = {12, 12, bx, 40}; DrawTextW(dc, T(L"TAB"), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, FONT); SetTextColor(dc, RUNNING ? H->color(JDH_C_ACCENT) : H->color(JDH_C_DIM));
    RECT wr = {130, 12, bx, 40}; DrawTextW(dc, WHEN, -1, &wr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (TSL) { RECT lr = {12, 50, 12 + 58, 78}; SetTextColor(dc, H->color(JDH_C_DIM)); DrawTextW(dc, T(L"TS_LABEL"), -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE); }   /* (0.9.7a) 시점 */
    RECT area = {12, HDRH, r.right - 12, r.bottom - 12};
    if (RUNNING) {
        if (!IsWindowVisible(SCREEN)) { SetTextColor(dc, H->color(JDH_C_DIM)); DrawTextW(dc, T(L"RUN_HINT"), -1, &area, DT_LEFT | DT_WORDBREAK); }
    } else if (SHOT && !MSGT[0]) {
        int aw = area.right - area.left, ah = area.bottom - area.top; double k = (double)aw / SW; if ((double)ah / SH < k) k = (double)ah / SH; if (RESW > 0 && RESH > 0 && k > 1) k = 1;   /* (0.9.7a) 탭에 맞춰 크게 (작은 그림으로 두지 않음) · 정한 해상도는 그 크기 */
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
    if (EDIT) edRefresh(0);
    if (EXPON) { tsTick(); if (!CT->replaying) { mlPoll(); if (OTREE && (CT->paused || ++OBJTICK % 5 == 0)) objRefresh(0); } }   /* (0.9.7a) */
}
static LRESULT CALLBACK ViewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC wdc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HDC dc = CreateCompatibleDC(wdc); HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom); HGDIOBJ ob = SelectObject(dc, bm);
        paint(h, dc); BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_HSCROLL: if (TSL && (HWND)lp == TSL) {   /* (0.9.7a) 시점 슬라이더: 끄는 동안은 초 칸만 · 놓으면 그 시각으로 */
            int pos = (int)SendMessageW(TSL, TBM_GETPOS, 0, 0);
            if (LOWORD(wp) == TB_THUMBTRACK) { TDRAG = 1; wchar_t t[32]; _snwprintf(t, 32, L"%.1f", pos / 10.0); t[31] = 0; SetWindowTextW(TSEC, t); return 0; }
            if (LOWORD(wp) == TB_ENDTRACK) { TDRAG = 0; if (live() && abs(pos * 100 - (int)CT->vt) >= 100) seekTo(pos * 100); return 0; }
            return 0; }
        if (EDIT && lp) { for (int k = 0; k < 4; k++) if ((HWND)lp == ETB[k]) { edCamSend(); return 0; } } break;
    case WM_CTLCOLORSTATIC: if (TSL && ((HWND)lp == TSL || (HWND)lp == TTOT)) { static HBRUSH tb; static COLORREF tc = (COLORREF)-1; COLORREF c = H->color(JDH_C_BG); if (!tb || tc != c) { if (tb) DeleteObject(tb); tb = CreateSolidBrush(c); tc = c; }
            SetBkColor((HDC)wp, c); SetTextColor((HDC)wp, H->color(JDH_C_DIM)); return (LRESULT)tb; }
        if (EDIT) { static HBRUSH bb; static COLORREF bc = (COLORREF)-1; COLORREF c = H->color(JDH_C_BG); if (!bb || bc != c) { if (bb) DeleteObject(bb); bb = CreateSolidBrush(c); bc = c; }
        HWND cw = (HWND)lp; if (cw == ECAM || GetDlgCtrlID(cw) == 0) { SetBkColor((HDC)wp, c); SetTextColor((HDC)wp, H->color(cw == ESEL ? JDH_C_ACCENT : JDH_C_TEXT)); return (LRESULT)bb; } } break;
    case WM_SIZE: layoutBtns(LOWORD(lp)); InvalidateRect(h, NULL, FALSE);
        if (SHOT && !RUNNING && !(RESW > 0 && RESH > 0)) { int w = LOWORD(lp) - 24, hh = HIWORD(lp) - HDRH - 12; if (w >= 160 && hh >= 120 && (abs(w - SW) > 40 || abs(hh - SH) > 40)) SetTimer(h, 2, 700, NULL); }   /* (0.9.7a) 탭 크기가 바뀌면 그 크기로 다시 찍음 (늘린 흐린 그림이 남지 않게) */
        return 0;
    case WM_TIMER: if (wp == 5) { if (!H->running()) { KillTimer(h, 5); seekRunNow(); } else if (++PENDSN > 150) { KillTimer(h, 5); PENDSEEK = 0; H->status(T(L"RUN_FAIL")); } return 0; }   /* (0.9.7a) 시점: 앞 실행이 끝나길 기다림 */
        if (wp == 6) { KillTimer(h, 6); RETRYSEEK = 0; seekRunNow(); return 0; }
        if (wp == 4) { KillTimer(h, 4); int k = RETRYPT; RETRYPT = 0; if (k) loadPoint(k); return 0; }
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
        case ID_EMU_EDIT: edToggle(); return 0;
        case ID_EMU_FULL: fullToggle(); return 0;
        case ID_EMU_FREE: freeToggle(); return 0;
        case ID_ED_MOVE: case ID_ED_ROT: case ID_ED_SCALE: case ID_ED_PIVOT: { char r[64]; ctlCmd(LOWORD(wp) == ID_ED_MOVE ? "tool move" : LOWORD(wp) == ID_ED_ROT ? "tool rot" : LOWORD(wp) == ID_ED_PIVOT ? "tool pivot" : "tool scale", r, sizeof r); edTools(); return 0; }
        case ID_ED_APPLY: edApply(); return 0;
        case ID_ED_TBR: tbrSend(); return 0;
        case ID_ED_TBRM: if (HIWORD(wp) == CBN_SELCHANGE) tbrSend(); return 0;
        case ID_ED_TBRE0: case ID_ED_TBRE0 + 1: case ID_ED_TBRE0 + 2: if (HIWORD(wp) == EN_KILLFOCUS) tbrSend(); return 0;
        case ID_ED_TBRSAVE: tbrSave(); return 0;
        case ID_ED_PCD: if (SendMessageW(EPCD, BM_GETCHECK, 0, 0) == BST_CHECKED && SEL[0] && !strcmp(SELKIND, "2d") && !pcdNow()) H->status(T(L"ED_PCDNONE")); edRefresh(1); return 0;
        case ID_ED_GOTO: edGoto(); return 0;
        case ID_ED_COPY: edCopy(); return 0;
        case ID_ED_PATCH: edPatch(); return 0;
        case ID_ED_ML: edModelList(); return 0;
        case ID_ED_CAM: if (SendMessageW(ECAM, BM_GETCHECK, 0, 0) == BST_CHECKED) edCamSend(); else { char r[64]; ctlCmd("cam off", r, sizeof r); edRefresh(1); } return 0;
        case ID_ED_CAMOFF: { char r[64]; ctlCmd("cam off", r, sizeof r); freeLabel(0); edRefresh(1); return 0; }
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
    if (TSEC && msg == WM_KEYDOWN && wp == VK_RETURN && to == TSEC) { wchar_t t[32]; GetWindowTextW(TSEC, t, 32); wchar_t *e; double v = wcstod(t, &e); if (e != t) seekTo((int)(v * 1000 + 0.5)); else H->status(T(L"ED_BADNUM")); return 1; }   /* (0.9.7a) 초 칸 + Enter = 그 시각으로 */
    if (FULL && msg == WM_KEYDOWN && wp == VK_ESCAPE) { fullToggle(); return 1; }
    if (EXPON && msg == WM_KEYDOWN && wp == VK_F11 && (FULL || IsWindowVisible(VIEW))) { fullToggle(); return 1; }   /* (0.9.7a) F11 = 전체화면 (Emulator 탭에서) */
    if (EDIT && msg == WM_KEYDOWN && wp == VK_RETURN) { for (int k = 0; k < 9; k++) if (to == EE[k]) { edApply(); return 1; } for (int k = 0; k < 3; k++) if (to == ET[k]) { edCamSend(); return 1; } }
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
JDH_PLUGIN int emulator_ctl(const char *c, char *rep, int cap) { return ctlCmd(c, rep, cap); }   /* (0.9.7a) 실행 중인 게임에 제어 명령 (tool · sel · edit …) — 시험 · 다른 플러그인 */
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
    edCreate(); edShow(0);
    { wchar_t ev[8]; EXPON = GetEnvironmentVariableW(L"JDH_EXPERIMENTAL", ev, 8) && ev[0] == L'1'; if (!EXPON) { ShowWindow(BT[6], SW_HIDE); ShowWindow(BT[7], SW_HIDE); ShowWindow(BT[8], SW_HIDE); } }   /* 「편집」 = 시범적 기능 (0.9.6b · Dev. 설정의 스위치가 넘겨 줌) · 「전체화면」 (0.9.7a) */
    if (EXPON) {   /* (0.9.7a) 시점 슬라이더 (머리 둘째 줄) · 초 칸 · 끝 시각 */
        TSL = CreateWindowExW(0, TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_BOTTOM, 72, 50, 200, 28, VIEW, (HMENU)(INT_PTR)ID_EMU_TSL, NULL, NULL);
        SendMessageW(TSL, TBM_SETRANGE, TRUE, MAKELPARAM(0, 0)); SendMessageW(TSL, TBM_SETPAGESIZE, 0, 10); SendMessageW(TSL, TBM_SETLINESIZE, 0, 1);
        TSEC = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"0.0", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 52, 76, 24, VIEW, (HMENU)(INT_PTR)ID_EMU_TSEC, NULL, NULL); SendMessageW(TSEC, WM_SETFONT, (WPARAM)FONT, TRUE);
        TTOT = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE, 0, 52, 110, 24, VIEW, NULL, NULL, NULL); SendMessageW(TTOT, WM_SETFONT, (WPARAM)FONT, TRUE);
        EnableWindow(TSL, FALSE); EnableWindow(TSEC, FALSE);
        objCreate();
    }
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
