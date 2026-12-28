/* Emulator — JawBreaker Dev. 공식 플러그인 (API II · OS 공통 칸 · 0.10.1 — Windows · 리눅스 Dev. 가 같은 소스)
 *   도구 막대 ▣ 단추 · ☰ · Ctrl+Shift+E 로 엶 · 탭 줄에 늘 「초기 실행 예시」 탭 (프로젝트를 열면 맨 앞에)
 *   ① 실행 전: 그 프로젝트를 창을 숨긴 채 실행해 시작 직후 (게임 시각 1 ms) 를 탭 크기로 찍어 보여 줌 (jdh run … --shot --hide)
 *      DisPlayer 나 obJector 가 필요 (화면을 여는 프로젝트만) · 저장할 때마다 다시 찍음 · 「다시 찍기」
 *   ② ▶ 실행 (🐞 도) = 게임 창이 이 탭 안에 끼워져 돎 (cvNative → 실행기의 JDH_RUN_EMBED · Windows = HWND · 리눅스 = X11 창)
 *      「일시 정지」 · Alt+Space = 게임 시계째 멈춤 / 계속 · 「배속」 = 0.25× ~ 8×
 *   ③ 「지점 저장」 = 처음부터 지금까지의 입력 + 처음 파일 상태 + 난수 씨 · 9개까지 · 「지점 불러오기」 = 그 지점까지 다시 재생한 뒤 멈춤
 *   ④ 「매크로」 = 실행 창 왼쪽 칸 (켜고 끔): 5개 (프로젝트/emulator/macros) · 줄마다 ▸ 로 명령 줄 펼치기 · 명령어 도움말도 펼칠 때만 · 줄 코드 (JB · 파이썬 형식) · 편집은 Dev. 편집기에서 (Ctrl+S 로 반영)
 *   ⑤ 화면 해상도 = Dev. 설정 「기능」 탭의 「Emulator 화면」 단추 (가로×세로 · 0 = 탭에 맞춤)
 *   ⑥ 「편집」 (시범적 기능) = 일시 정지한 채 오브젝트를 고르고 손잡이로 옮기기 · 돌리기 · 크기 · 피벗 — 오른쪽 칸 (칸을 누르면 값 입력)
 *      「오브젝트」 도구 창 (왼쪽 줄) = 실행 중인 오브젝트 트리 · 누르면 강조 + ModelList 에 그것만
 *   OS 공통 칸 (u* · cv*) 만 씀 — 글 = UTF-8 · Windows 전용은 전체화면 때 창 최대화 · Alt+Space 키 훅 (Dev. 쪽 포커스) 뿐
 *   만들기: jdh plugin build sdk/plugins/emulator --all → jdh plugin pack sdk/plugins/emulator
 */
#include "jdh_plugin.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <stdarg.h>
#include <stdint.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/mman.h>
#endif
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define PN 1024   /* 경로 칸 (UTF-8) */
#define NBTN 9
#define MAXPT 9
static const JdhHost *H;
static const char *T(const char *key) { const char *s = H && H->uTr ? H->uTr("emulator", key) : NULL; return s ? s : key; }   /* 보이는 글 = lang/<언어>.json */
static void logf_(const char *fmt, ...) { char b[2048]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap); H->uLog(b); }
static void stf(const char *fmt, ...) { char b[1024]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap); H->uStatus(b); }
static int TAB, OBJP;            /* cv 창 번호: 탭 · 오브젝트 도구 창 */
static int SC = 100;                   /* 화면 배율 % */
static int S(int v) { return v * SC / 100; }
static uint32_t *SHOT; static int SW, SH;   /* 미리보기 그림 (0x00RRGGBB) */
static char MSGT[2048];                /* 그림 대신 보일 글 */
static char WHEN[160];                 /* 찍은 시각 · 실행 상태 */
static int BUSY, AGAIN;
static char BMP[PN], CTLF[PN], ROOT[PN], PROOT[PN];   /* ROOT = 설정 폴더/emulator/<id> (실행 기록 · 제어) · PROOT = 프로젝트/emulator (지점 · 매크로 · 0.10.2) */
static int SPEED = 100, RUNNING, LOADPT, RESW, RESH, RATW = 16, RATH = 9;   /* RESW × RESH = 정한 픽셀 (0 = 없음) · RATW : RATH = 화면 비율 (0 = 칸을 꽉 채움) */
static void resFit(int aw, int ah, int *w, int *h) {   /* aw × ah 칸에 놓을 게임 화면 크기: 정한 픽셀 (칸보다 크면 비율대로 줄임) · 없으면 비율을 지켜 가장 크게 */
    int rw = RESW > 0 && RESH > 0 ? RESW : RATW, rh = RESW > 0 && RESH > 0 ? RESH : RATH; *w = aw; *h = ah; if (rw <= 0 || rh <= 0) return;
    if ((long long)aw * rh > (long long)ah * rw) *w = (int)(((long long)ah * rw + rh / 2) / rh); else *h = (int)(((long long)aw * rh + rw / 2) / rw);
    if (RESW > 0 && RESH > 0 && *w >= RESW) { *w = RESW; *h = RESH; }
    if (*w < 1) *w = 1; if (*h < 1) *h = 1;
}
static int LASTW, LASTH;               /* 탭 크기 (마지막 그림) */

/* ---- 파일 도움 (경로 = UTF-8 · Windows 는 wchar_t API) ---- */
typedef void (*DirFn)(const char *name, int dir, long long size, void *ud);
#ifdef _WIN32
static wchar_t *Wd(const char *s) { int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0); wchar_t *w = malloc((n + 1) * sizeof(wchar_t)); MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n); w[n] = 0; return w; }
static FILE *fOpen(const char *p, const char *m) { wchar_t *w = Wd(p), wm[8]; int i = 0; for (; m[i] && i < 7; i++) wm[i] = (wchar_t)m[i]; wm[i] = 0; FILE *f = _wfopen(w, wm); free(w); return f; }
static void mkOne(const char *p) { wchar_t *w = Wd(p); CreateDirectoryW(w, NULL); free(w); }
static int attrOf(const char *p) { wchar_t *w = Wd(p); DWORD a = GetFileAttributesW(w); free(w); return a == INVALID_FILE_ATTRIBUTES ? -1 : (a & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0; }
static void rmFile(const char *p) { wchar_t *w = Wd(p); SetFileAttributesW(w, FILE_ATTRIBUTE_NORMAL); DeleteFileW(w); free(w); }
static void rmDir(const char *p) { wchar_t *w = Wd(p); RemoveDirectoryW(w); free(w); }
static void dirEach(const char *dir, DirFn fn, void *ud) {
    char pat[PN + 4]; snprintf(pat, sizeof pat, "%s\\*", dir); wchar_t *w = Wd(pat); WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(w, &f); free(w); if (h == INVALID_HANDLE_VALUE) return;
    do { if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue; char n[PN]; WideCharToMultiByte(CP_UTF8, 0, f.cFileName, -1, n, PN, NULL, NULL); n[PN - 1] = 0;
        fn(n, (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, ((long long)f.nFileSizeHigh << 32) | f.nFileSizeLow, ud); } while (FindNextFileW(h, &f));
    FindClose(h);
}
static void msleep(int ms) { Sleep(ms); }
static unsigned long pidNow(void) { return GetCurrentProcessId(); }
static void tmpDir(char *o, int n) { wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); WideCharToMultiByte(CP_UTF8, 0, t, -1, o, n, NULL, NULL); o[n - 1] = 0; size_t L = strlen(o); while (L && (o[L - 1] == '\\' || o[L - 1] == '/')) o[--L] = 0; }
#else
static FILE *fOpen(const char *p, const char *m) { return fopen(p, m); }
static void mkOne(const char *p) { mkdir(p, 0755); }
static int attrOf(const char *p) { struct stat st; if (stat(p, &st)) return -1; return S_ISDIR(st.st_mode) ? 1 : 0; }
static void rmFile(const char *p) { unlink(p); }
static void rmDir(const char *p) { rmdir(p); }
static void dirEach(const char *dir, DirFn fn, void *ud) {
    DIR *d = opendir(dir); if (!d) return; struct dirent *e;
    while ((e = readdir(d))) { if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue; char p[PN * 2]; snprintf(p, sizeof p, "%s/%s", dir, e->d_name); struct stat st; if (lstat(p, &st)) continue;
        fn(e->d_name, S_ISDIR(st.st_mode), (long long)st.st_size, ud); }
    closedir(d);
}
static void msleep(int ms) { usleep((useconds_t)ms * 1000); }
static unsigned long pidNow(void) { return (unsigned long)getpid(); }
static void tmpDir(char *o, int n) { const char *t = getenv("TMPDIR"); snprintf(o, n, "%s", t && *t ? t : "/tmp"); size_t L = strlen(o); while (L > 1 && o[L - 1] == '/') o[--L] = 0; }
#endif
static int exists(const char *p) { return attrOf(p) >= 0; }
static void pjoin(char *o, const char *a, const char *b) { snprintf(o, PN, "%s/%s", a, b); }
static char *readA(const char *p, size_t *n) {
    FILE *f = fOpen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET); if (sz < 0) sz = 0;
    char *b = malloc((size_t)sz + 1); size_t rd = b ? fread(b, 1, (size_t)sz, f) : 0; fclose(f); if (!b) return NULL; b[rd] = 0; if (n) *n = rd; return b;
}
static int writeA(const char *p, const char *b, size_t n) { FILE *f = fOpen(p, "wb"); if (!f) return 0; size_t w = n ? fwrite(b, 1, n, f) : 0; fclose(f); return w == n; }
static void mkdirs(const char *p) {
    char t[PN]; snprintf(t, sizeof t, "%s", p); size_t L = strlen(t);
    size_t st = 1; if (L > 2 && t[1] == ':') st = 3;   /* C:\ */
    for (size_t i = st; i < L; i++) if (t[i] == '/' || t[i] == '\\') { char c = t[i]; t[i] = 0; mkOne(t); t[i] = c; }
    mkOne(t);
}
static void delCb(const char *name, int dir, long long sz, void *ud);
static void delTree(const char *dir) { if (attrOf(dir) != 1) { if (exists(dir)) rmFile(dir); return; } dirEach(dir, delCb, (void *)dir); rmDir(dir); }
static void delCb(const char *name, int dir, long long sz, void *ud) { (void)sz; char p[PN]; pjoin(p, (const char *)ud, name); if (dir) delTree(p); else rmFile(p); }
static int copyFile(const char *a, const char *b) {
    FILE *f = fOpen(a, "rb"); if (!f) return 0; FILE *g = fOpen(b, "wb"); if (!g) { fclose(f); return 0; }
    char buf[65536]; size_t n; while ((n = fread(buf, 1, sizeof buf, f)) > 0) fwrite(buf, 1, n, g); fclose(f); fclose(g); return 1;
}
typedef struct { const char *src, *dst; } CpCtx;
static void copyTree(const char *src, const char *dst);
static void cpCb(const char *name, int dir, long long sz, void *ud) { (void)sz; CpCtx *c = ud; char a[PN], b[PN]; pjoin(a, c->src, name); pjoin(b, c->dst, name); if (dir) copyTree(a, b); else copyFile(a, b); }
static void copyTree(const char *src, const char *dst) { mkdirs(dst); CpCtx c = { src, dst }; dirEach(src, cpCb, &c); }
static void rp(char *o, const char *fmt, ...) { char t[PN]; va_list ap; va_start(ap, fmt); vsnprintf(t, sizeof t, fmt, ap); va_end(ap); snprintf(o, PN, "%s/%s", ROOT, t); }
static void pp(char *o, const char *fmt, ...) { char t[PN]; va_list ap; va_start(ap, fmt); vsnprintf(t, sizeof t, fmt, ap); va_end(ap); snprintf(o, PN, "%s/%s", PROOT, t); }   /* 프로젝트/emulator/… */
static void nowStr(char *o, int n, const char *fmt) { time_t t = time(NULL); struct tm *m = localtime(&t); if (m) strftime(o, (size_t)n, fmt, m); else o[0] = 0; }
static unsigned long long rnd64(void) {
    static unsigned long long x; int loc; x ^= (unsigned long long)time(NULL) * 6364136223846793005ULL ^ (unsigned long long)clock() << 20 ^ (unsigned long long)(uintptr_t)&loc ^ ((unsigned long long)pidNow() << 32);
    for (int i = 0; i < 4; i++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; x += (unsigned long long)rand() << (i * 8); } return x ? x : 1;
}

/* ---- 제어 파일 (runtime/src/emu.c 의 EmuCtl 과 같은 배치 · Windows = 파일 매핑 · 그 밖 = mmap) ---- */
typedef struct { int magic; volatile int pause, paused, macroSeq, macroStop, macroRun; volatile double vt; volatile int replaying, pid, frames, speed; char macro[8192];
    volatile int cmdSeq, cmdDone; char cmd[1024]; char reply[32768]; volatile int fullReq, recReq; } EmuCtl;   /* fullReq = 게임 창에서 F11 */
static EmuCtl *CT;
static void ctlMap(void) {
    if (CT) return;
#ifdef _WIN32
    wchar_t *w = Wd(CTLF); HANDLE f = CreateFileW(w, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL); free(w); if (f == INVALID_HANDLE_VALUE) return;
    HANDLE m = CreateFileMappingW(f, NULL, PAGE_READWRITE, 0, sizeof(EmuCtl), NULL); CloseHandle(f); if (!m) return;
    CT = (EmuCtl *)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(EmuCtl)); CloseHandle(m);
#else
    int fd = open(CTLF, O_RDWR | O_CREAT, 0600); if (fd < 0) return;
    if (ftruncate(fd, sizeof(EmuCtl)) == 0) { void *p = mmap(NULL, sizeof(EmuCtl), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); if (p != MAP_FAILED) CT = p; }
    close(fd);
#endif
}
static void ctlUnmap(void) {
    if (!CT) return;
#ifdef _WIN32
    UnmapViewOfFile(CT);
#else
    munmap(CT, sizeof(EmuCtl));
#endif
    CT = NULL;
}
static int live(void) { return RUNNING && CT && CT->magic == 0x4345424A; }
static int ctlCmd(const char *c, char *rep, int cap) {
    if (rep && cap) rep[0] = 0;
    if (!live()) return 0;
    int sq = CT->cmdSeq + 1; strncpy(CT->cmd, c, sizeof CT->cmd - 1); CT->cmd[sizeof CT->cmd - 1] = 0; __sync_synchronize(); CT->cmdSeq = sq;
    for (int i = 0; i < 200; i++) { if (CT->cmdDone == sq) { __sync_synchronize(); if (rep) { strncpy(rep, CT->reply, cap - 1); rep[cap - 1] = 0; } return 1; } msleep(2); }
    return 0;   /* 실행기가 바쁨 (0.4 초) */
}

/* ---- 타이머 (uTimer 는 되풀이 — fn 이 0 을 돌려주면 멈춤) ---- */
typedef int (*TFn)(void);
enum { TM_RESHOT, TM_PENDPT, TM_RETRYPT, TM_PENDSEEK, TM_RETRYSEEK, TM_SHOTTO, TM_N };
typedef struct { int id; TFn fn; } Tm;
static Tm TMS[TM_N];
static void tmCb(void *ud) { Tm *t = ud; if (!t->id) return; int id = t->id; if (!t->fn || !t->fn()) { if (t->id == id) { H->uTimerStop(id); t->id = 0; } } }
static void tmSet(int k, int ms, TFn fn) { if (TMS[k].id) H->uTimerStop(TMS[k].id); TMS[k].fn = fn; TMS[k].id = H->uTimer(ms, tmCb, &TMS[k]); }
static void tmKill(int k) { if (TMS[k].id) { H->uTimerStop(TMS[k].id); TMS[k].id = 0; } }

/* ---- 프로젝트 일련번호 (project.jbs 의 id = 16자리 16진수 · 없으면 넣음) → ROOT = 설정 폴더/emulator/<id> ---- */
static const char *proj(void) { const char *p = H->uProject ? H->uProject() : ""; return p ? p : ""; }
static void ptUpgrade(void);
static int projRoot(void) {
    const char *pj = proj(); if (!*pj) return 0;
    char jp[PN]; pjoin(jp, pj, "project.jbs");
    size_t n = 0; char *s = readA(jp, &n); if (!s) return 0;
    char id[40] = "";
    for (char *ln = s; ln && *ln; ) {
        char *e = strchr(ln, '\n'); char *a = ln; while (*a == ' ' || *a == '\t') a++;
        if (a[0] == 'i' && a[1] == 'd' && (a[2] == ' ' || a[2] == '\t' || a[2] == '=')) { char *v = strchr(a, '='); if (v) { v++; while (*v == ' ' || *v == '\t') v++; int k = 0; while (k < 32 && isxdigit((unsigned char)v[k])) { id[k] = v[k]; k++; } id[k] = 0; } }
        ln = e ? e + 1 : NULL;
    }
    if (!id[0]) {   /* 처음: 무작위 번호를 한 줄 덧붙임 (폴더를 옮겨도 같은 매크로 · 지점) */
        snprintf(id, sizeof id, "%016llx", rnd64());
        size_t L = strlen(s); char *o = malloc(L + 64); memcpy(o, s, L); if (L && s[L - 1] != '\n') o[L++] = '\n';
        L += (size_t)sprintf(o + L, "id = %s\n", id); writeA(jp, o, L); free(o);
        H->uLog(T("ID_ADDED"));
    }
    free(s);
    const char *cd = H->uConfigDir ? H->uConfigDir() : ""; if (!cd || !*cd) return 0;
    snprintf(ROOT, sizeof ROOT, "%s/emulator/%s", cd, id); mkdirs(ROOT);
    snprintf(PROOT, sizeof PROOT, "%s/emulator", pj);
    {   /* 지점 · 매크로는 프로젝트 폴더에 (옮기거나 다른 PC 로 복사해도 같이) — 예전 위치 (설정 폴더) 에 있던 것은 한 번 옮김 */
        static const char *K[2] = { "points", "macros" }; int moved = 0;
        for (int i = 0; i < 2; i++) { char a[PN], b[PN]; rp(a, "%s", K[i]); pp(b, "%s", K[i]); if (attrOf(a) == 1 && !exists(b)) { copyTree(a, b); delTree(a); moved = 1; } }
        if (moved) { ptUpgrade(); H->uLog(T("PT_MOVED")); }
    }
    return 1;
}

/* ---- 프로젝트에 DisPlayer · obJector 가 있는지 (.jb · .jbl · build 등은 뺌 · 깊이 4) ---- */
typedef struct { const char *dir; int depth, found; } ScanCtx;
static void scanDir(ScanCtx *c);
static int icaseEnd(const char *s, const char *suf) { size_t a = strlen(s), b = strlen(suf); if (a < b) return 0; for (size_t i = 0; i < b; i++) if (tolower((unsigned char)s[a - b + i]) != suf[i]) return 0; return 1; }
static int icaseEq(const char *a, const char *b) { for (; *a && *b; a++, b++) if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0; return *a == *b; }
static void scanCb(const char *n, int dir, long long sz, void *ud) {
    ScanCtx *c = ud; if (c->found || n[0] == '.') return; char p[PN]; pjoin(p, c->dir, n);
    if (dir) { if (c->depth >= 4 || icaseEq(n, "build") || icaseEq(n, "ext") || icaseEq(n, "node_modules") || icaseEq(n, "__pycache__") || strstr(n, "_data")) return;
        ScanCtx k = { p, c->depth + 1, 0 }; scanDir(&k); c->found |= k.found; return; }
    if (!(icaseEnd(n, ".jb") || icaseEnd(n, ".jbl")) || sz > 4 * 1024 * 1024) return;
    char *b = readA(p, NULL); if (b) { c->found = strstr(b, "Use DisPlayer") || strstr(b, "Use obJector"); free(b); }
}
static void scanDir(ScanCtx *c) { dirEach(c->dir, scanCb, c); }

/* ---- 찍기 (uSpawn: jdh run … --shot · 끝나면 BMP 를 읽음) ---- */
static void setMsg(const char *t) { snprintf(MSGT, sizeof MSGT, "%s", t); }
static void redraw(void) { if (TAB) H->cvRedraw(TAB); }
static uint32_t *bmpLoad(const char *path, int *w, int *h) {   /* 24 · 32 비트 BMP (아래→위 · 위→아래) → 0x00RRGGBB */
    size_t n = 0; unsigned char *b = (unsigned char *)readA(path, &n); if (!b) return NULL; uint32_t *px = NULL;
    if (n > 54 && b[0] == 'B' && b[1] == 'M') {
        uint32_t off = b[10] | b[11] << 8 | b[12] << 16 | (uint32_t)b[13] << 24; int32_t W = (int32_t)(b[18] | b[19] << 8 | b[20] << 16 | (uint32_t)b[21] << 24), Hh = (int32_t)(b[22] | b[23] << 8 | b[24] << 16 | (uint32_t)b[25] << 24); int bpp = b[28] | b[29] << 8;
        int td = Hh < 0; if (td) Hh = -Hh;
        if (W > 0 && Hh > 0 && W <= 16384 && Hh <= 16384 && (bpp == 24 || bpp == 32)) {
            size_t row = bpp == 24 ? (((size_t)W * 3 + 3) & ~(size_t)3) : (size_t)W * 4;
            if (off + row * (size_t)Hh <= n && (px = malloc((size_t)W * Hh * 4))) {
                for (int y = 0; y < Hh; y++) { const unsigned char *r = b + off + row * (size_t)(td ? y : Hh - 1 - y); uint32_t *o = px + (size_t)y * W;
                    for (int x = 0; x < W; x++) { const unsigned char *q = r + (size_t)x * (bpp / 8); o[x] = (uint32_t)q[2] << 16 | (uint32_t)q[1] << 8 | q[0]; } }
                *w = W; *h = Hh; } } }
    free(b); return px;
}
static int hasX(const char *s, size_t L) { for (size_t i = 0; i + 2 < L; i++) if ((unsigned char)s[i] == 0xE2 && (unsigned char)s[i + 1] == 0x9C && (unsigned char)s[i + 2] == 0x96) return 1; return 0; }   /* ✖ */
static int SPID, SHOTTIMEOUT;
static void capture(void);
static int shotTo(void) { SHOTTIMEOUT = 1; if (SPID) H->uSpawnKill(SPID); return 0; }
static void shotDone(int code, const char *out, void *ud) {
    (void)ud; SPID = 0; tmKill(TM_SHOTTO);
    int w = 0, h = 0; uint32_t *px = code >= 0 && exists(BMP) ? bmpLoad(BMP, &w, &h) : NULL;
    if (px) {
        free(SHOT); SHOT = px; SW = w; SH = h; MSGT[0] = 0;
        if (!RUNNING) { char t[32]; nowStr(t, sizeof t, "%H:%M:%S"); int hh = 0, mm = 0, ss = 0; sscanf(t, "%d:%d:%d", &hh, &mm, &ss); snprintf(WHEN, sizeof WHEN, T("SHOT_AT"), hh, mm, ss); }
        H->uLog(T("LOG_SHOT"));
    } else {   /* 오류 줄 (✖ …) 만 골라 보여 줌 */
        char m[2048]; m[0] = 0; size_t ml = 0;
        if (SHOTTIMEOUT) ml = (size_t)snprintf(m, sizeof m, "%s", T("TIMEOUT"));
        for (const char *ln = out ? out : ""; *ln; ) { const char *e = strchr(ln, '\n'); size_t L = e ? (size_t)(e - ln) : strlen(ln);
            if (L && L < 600 && hasX(ln, L) && ml + L + 2 < sizeof m) { memcpy(m + ml, ln, L); ml += L; if (m[ml - 1] == '\r') ml--; m[ml++] = '\n'; m[ml] = 0; }
            ln = e ? e + 1 : ln + L; }
        if (code == -1) snprintf(m, sizeof m, T("NO_JDH"), H->uJdhPath ? H->uJdhPath() : "jdh");
        if (!m[0]) snprintf(m, sizeof m, T(exists(BMP) ? "SHOT_READ_FAIL" : "SHOT_FAIL"), code);
        { size_t L = strlen(m); while (L && (m[L - 1] == '\n' || m[L - 1] == '\r')) m[--L] = 0; }
        setMsg(m); logf_(T("LOG_SHOT_FAIL"), MSGT);
    }
    SHOTTIMEOUT = 0; BUSY = 0; redraw();
    if (AGAIN) { AGAIN = 0; capture(); }
}
static int HDRH(void);
/* 화면 단위의 기준: 정한 해상도 · 비율이면 이 모니터의 전체화면 → 탭은 그것을 줄인 모습 (displayX · Y 와 px 가 전체화면과 같음) */
static void refStr(char *v, int n) {
    if (RESW > 0 && RESH > 0) snprintf(v, n, "%dx%d", RESW, RESH);
    else if (RATW > 0 && RATH > 0) snprintf(v, n, "%d:%d", RATW, RATH);
    else snprintf(v, n, "%d:%d", LASTW > S(24) + 160 ? LASTW - S(24) : 160, LASTH > HDRH() + S(12) + 120 ? LASTH - HDRH() - S(12) : 120);
}
static void capture(void) {
    if (!TAB || RUNNING) return;
    const char *pj = proj(); if (!*pj) { setMsg(T("NO_PROJECT")); redraw(); return; }
    if (BUSY) { AGAIN = 1; return; }   /* 찍는 중이면 끝난 뒤 한 번 더 */
    ScanCtx sc = { pj, 0, 0 }; scanDir(&sc);
    if (!sc.found) { setMsg(T("NEED_DIS")); free(SHOT); SHOT = NULL; redraw(); return; }
    int w = (LASTW > 0 ? LASTW : 900) - S(24), h = (LASTH > 0 ? LASTH : 600) - HDRH() - S(12); if (w < 160) w = 160; if (h < 120) h = 120;   /* 실행 화면과 같은 크기 · 정한 해상도가 있으면 그것 */
    if (RESW > 0 && RESH > 0) { w = RESW; h = RESH; } else resFit(w, h, &w, &h);
    const char *jdh = H->uJdhPath ? H->uJdhPath() : ""; if (!jdh || !*jdh) { char m[PN + 200]; snprintf(m, sizeof m, T("NO_JDH"), "jdh"); setMsg(m); redraw(); return; }
    rmFile(BMP);
    char sz[40]; snprintf(sz, sizeof sz, "%dx%d", w, h);
    char rf[48]; refStr(rf, sizeof rf);
    const char *argv[] = { jdh, "run", pj, "--shot", BMP, "--shot-at", "1", "--size", sz, "--ref", rf, "--hide", "--mute", NULL };
    BUSY = 1; SHOTTIMEOUT = 0; setMsg(T("SHOOTING")); redraw();
    SPID = H->uSpawn(argv, pj, shotDone, NULL);
    if (!SPID) { BUSY = 0; char m[PN + 200]; snprintf(m, sizeof m, T("NO_JDH"), jdh); setMsg(m); redraw(); return; }
    tmSet(TM_SHOTTO, 180000, shotTo);   /* 처음 한 번은 실행기 빌드로 오래 걸림 · 최대 3분 */
}

/* ---- 실행 · 일시 정지 · 배속 · 지점 ---- */
static int EDIT, EXPON, FULL, FREEC;
static int TMAXMS, TLON, SEEKMS = -1, SEEKGO, PENDSEEK, PENDSN, RETRYSEEK, RETRYSN, MLSEEN = -1, OBJTICK; static double MTICK[64]; static int NMT;
static void togglePause(void) {
    if (!live()) { H->uStatus(T("NOT_RUNNING")); return; }
    CT->pause = !CT->pause; H->uStatus(CT->pause ? T("ST_PAUSED") : T("ST_RESUMED"));
    logf_(T("LOG_PAUSE"), CT->pause ? T("PAUSE") : T("RESUME"), CT->vt / 1000); redraw();
}
static const int SPDS[] = { 25, 50, 100, 150, 200, 400, 800 };
#define NSPD ((int)(sizeof SPDS / sizeof *SPDS))
static void spdLabel(char *o, int n) { if (SPEED % 100 == 0) snprintf(o, n, T("SPEED_D"), SPEED / 100); else snprintf(o, n, T("SPEED_G"), SPEED / 100.0); }
static void setSpeed(int k) { SPEED = k; if (CT) CT->speed = k; stf(T("SPEED_ST"), k / 100.0); redraw(); }
static void spdPick(int i, void *ud) { (void)ud; if (i >= 0 && i < NSPD) setSpeed(SPDS[i]); }
static void speedMenu(void) {   /* 「배속」 단추 → 고르기 */
    char m[600]; size_t n = 0; m[0] = 0;
    for (int i = 0; i < NSPD; i++) n += (size_t)snprintf(m + n, sizeof m - n, "%s%g×%s%s", SPDS[i] == SPEED ? "✓ " : "", SPDS[i] / 100.0, SPDS[i] == 100 ? T("NORMAL") : "", i + 1 < NSPD ? "\n" : "");
    H->uMenu(m, spdPick, NULL);
}
static void ptPath(char *o, int k, const char *rest) { if (rest[0]) pp(o, "points/%d/%s", k, rest); else pp(o, "points/%d", k); }
/* 지점 = points/N/point.json (게임 시각 · 저장 시각 · 난수 씨 · 배속 · 프레임 · 해상도 …) + inputs.txt (입력) + base/ (처음 파일 상태) */
static int jNum(const char *s, const char *key, double *v) { char k[64]; snprintf(k, sizeof k, "\"%s\"", key); const char *q = strstr(s, k); if (!q) return 0; q = strchr(q + strlen(k), ':'); if (!q) return 0; *v = atof(q + 1); return 1; }
static int jStr(const char *s, const char *key, char *o, int on) { char k[64]; snprintf(k, sizeof k, "\"%s\"", key); const char *q = strstr(s, k); o[0] = 0; if (!q) return 0; q = strchr(q + strlen(k), ':'); if (!q) return 0; q = strchr(q, '"'); if (!q) return 0; q++; int i = 0; while (*q && *q != '"' && i < on - 1) o[i++] = *q++; o[i] = 0; return 1; }
static char *ptJson(int k) { char p[PN]; ptPath(p, k, "point.json"); return readA(p, NULL); }
static int ptInfo(int k, double *at, char *when, int wn) {   /* 0 = 없음 */
    char *s = ptJson(k); if (!s) return 0;
    double v = 0; jNum(s, "gameTimeMs", &v); if (at) *at = v;
    if (when) jStr(s, "savedAt", when, wn);
    free(s); return 1;
}
static void ptWrite(int k, double at, const char *when, const char *seed, int paused, int frames) {
    char p[PN], b[2048]; ptPath(p, k, "point.json");
    int n = snprintf(b, sizeof b, "{\n  \"format\": \"jdh-emulator-point\",\n  \"version\": 1,\n  \"point\": %d,\n  \"gameTimeMs\": %.1f,\n  \"savedAt\": \"%s\",\n  \"seed\": \"%s\",\n  \"speed\": %g,\n  \"paused\": %s,\n  \"frames\": %d,\n  \"resolution\": [%d, %d],\n  \"inputs\": \"inputs.txt\",\n  \"files\": \"base\"\n}\n",
        k, at, when, seed, SPEED / 100.0, paused ? "true" : "false", frames, RESW, RESH);
    writeA(p, b, (size_t)n);
}
static void ptUpgrade(void) {   /* 예전 지점 (at.txt · seed.txt) → point.json */
    for (int k = 1; k <= MAXPT; k++) {
        char a[PN], sd[PN]; ptPath(a, k, "at.txt"); char *s = readA(a, NULL); if (!s) continue;
        double at = atof(s); char when[64] = ""; char *t = strchr(s, '\n'); if (t) { t++; char *e = strchr(t, '\n'); if (e) *e = 0; snprintf(when, sizeof when, "%s", t); } free(s);
        ptPath(sd, k, "seed.txt"); char *q = readA(sd, NULL); char seed[40] = ""; if (q) { int i = 0; while (i < 39 && q[i] >= '0' && q[i] <= '9') { seed[i] = q[i]; i++; } seed[i] = 0; free(q); }
        ptWrite(k, at, when, seed, 0, 0); rmFile(a); rmFile(sd);
    }
}
static int CURPT;   /* 마지막으로 저장 · 불러온 지점 — 지점 메뉴에서 ✓ + 열릴 때 선택 */
static void savePoint(void) {
    if (!live()) { H->uStatus(T("PT_ONLYRUN")); return; }
    if (CT->replaying) { H->uStatus(T("PT_REPLAYING")); return; }
    int k = 0; for (int i = 1; i <= MAXPT; i++) if (!ptInfo(i, NULL, NULL, 0)) { k = i; break; }
    if (!k) { H->uStatus(T("PT_FULL")); return; }
    int wasPaused = CT->pause; CT->pause = 1; msleep(60);   /* 저장하는 동안 멈춤 (기록 파일이 그 시각에서 끝나게) */
    double at = CT->vt;
    char dir[PN], a[PN], b[PN]; ptPath(dir, k, ""); delTree(dir); mkdirs(dir);
    rp(a, "session/rec.txt"); ptPath(b, k, "inputs.txt"); copyFile(a, b);
    rp(a, "session/base"); ptPath(b, k, "base"); if (exists(a)) copyTree(a, b); else mkdirs(b);
    char seed[40] = ""; { rp(a, "session/seed.txt"); char *q = readA(a, NULL); if (q) { int i = 0; while (i < 39 && q[i] >= '0' && q[i] <= '9') { seed[i] = q[i]; i++; } seed[i] = 0; free(q); } }
    char ws[40]; nowStr(ws, sizeof ws, "%Y-%m-%d %H:%M:%S");
    ptWrite(k, at, ws, seed, wasPaused, CT->frames); CURPT = k;
    CT->pause = wasPaused;
    char m[300]; snprintf(m, sizeof m, T("PT_SAVED"), k, at / 1000); H->uStatus(m); logf_("[Emulator] %s", m);
}
static int PENDPT, PENDN, RETRYPT, RETRYN;   /* 실행 중에 지점을 고르면: ■ 로 멈추고 실행이 정말 끝난 뒤에 불러옴 */
static void loadPoint(int k);
static int pendPtTick(void) { if (!H->running()) { int k = PENDPT; PENDPT = 0; if (k) loadPoint(k); return 0; } if (++PENDN > 150) { PENDPT = 0; H->uStatus(T("RUN_FAIL")); return 0; } return 1; }
static int retryPtTick(void) { int k = RETRYPT; RETRYPT = 0; if (k) loadPoint(k); return 0; }
static void loadPoint(int k) {
    double at; if (!ptInfo(k, &at, NULL, 0)) return;
    if (PENDPT || RETRYPT) return;   /* 이미 불러오는 중 */
    if (H->running()) { PENDPT = k; PENDN = 0; H->stop(); tmSet(TM_PENDPT, 40, pendPtTick); H->uStatus(T("PT_STOPPING")); return; }
    char a[PN], b[PN];
    ptPath(a, k, "work"); delTree(a); ptPath(b, k, "base"); copyTree(b, a);   /* 지점의 파일 = 처음 상태에서 다시 */
    rp(a, "session"); mkdirs(a);
    ptPath(a, k, "inputs.txt"); rp(b, "session/rec.txt"); copyFile(a, b);
    { char *js = ptJson(k), seed[40] = ""; if (js) { jStr(js, "seed", seed, sizeof seed); free(js); } rp(b, "session/seed.txt"); writeA(b, seed, strlen(seed)); }
    rp(b, "session/base"); delTree(b); ptPath(a, k, "base"); copyTree(a, b);
    LOADPT = k; CURPT = k;
    if (!H->run()) {   /* 앞 실행을 막 끝낸 직후에는 편집기가 아직 바쁠 수 있음 — 0.25 초마다 다시 (≤ 3 초) */
        LOADPT = 0;
        if (RETRYN < 12) { RETRYPT = k; RETRYN++; tmSet(TM_RETRYPT, 250, retryPtTick); return; }
        RETRYN = 0; H->uStatus(T("RUN_FAIL")); logf_("[Emulator] %s", T("RUN_FAIL")); return;
    }
    RETRYN = 0;
    char m[300]; snprintf(m, sizeof m, T("PT_GOTO"), k, at / 1000); H->uStatus(m); logf_("[Emulator] %s", m);
}
static int PTMAP[32];
static void delAllPick(int i, void *ud) { (void)ud; if (i == 1) { char d[PN]; pp(d, "points"); delTree(d); H->uStatus(T("PT_DELETED_ALL")); } }
static void ptPick(int i, void *ud) {
    (void)ud; if (i < 0 || i >= 32) return; int v = PTMAP[i];
    if (v > 0 && v <= MAXPT) loadPoint(v);
    else if (v > 100 && v <= 100 + MAXPT) { char d[PN]; ptPath(d, v - 100, ""); delTree(d); H->uStatus(T("PT_DELETED")); }
    else if (v == 200) { char m[600]; snprintf(m, sizeof m, "%s\n%s\n%s", T("PT_ASK_ALL"), T("DEL_ALL"), T("RES_CANCEL")); H->uMenu(m, delAllPick, NULL); }
}
static void pointMenu(void) {
    if (!projRoot()) return;
    char m[4096]; size_t n = 0; int k = 0, any = 0; m[0] = 0;
    for (int i = 1; i <= MAXPT; i++) { double at; char when[64]; if (!ptInfo(i, &at, when, 64)) continue; any = 1;
        char t[200]; snprintf(t, sizeof t, T("PT_ITEM"), i, at / 1000, when); n += (size_t)snprintf(m + n, sizeof m - n, "%s%s%s", k ? "\n" : "", i == CURPT ? "✓ " : "", t); PTMAP[k++] = i; }
    if (!any) { n += (size_t)snprintf(m + n, sizeof m - n, "%s", T("PT_NONE")); PTMAP[k++] = 0; }
    else { n += (size_t)snprintf(m + n, sizeof m - n, "\n-");
        for (int i = 1; i <= MAXPT; i++) { if (!ptInfo(i, NULL, NULL, 0)) continue; char t[80]; snprintf(t, sizeof t, T("PT_N"), i); n += (size_t)snprintf(m + n, sizeof m - n, "\n%s · %s", T("DEL"), t); PTMAP[k++] = 100 + i; }
        n += (size_t)snprintf(m + n, sizeof m - n, "\n%s", T("DEL_ALL")); PTMAP[k++] = 200; }
    H->uMenu(m, ptPick, NULL);
}
static uintptr_t NATH; static int NATON, NATX, NATY, NATW, NATH_;   /* 게임 창을 끼울 OS 창 (cvNative) · 보임 · 자리 */
static void natPlace(int on, int x, int y, int w, int h) {
    if (!TAB || !H->cvNative) return;
    if (!on) { if (NATON || !NATH) { NATH = H->cvNative(TAB, 0, 0, 0, 0); NATON = 0; } return; }
    if (NATON && x == NATX && y == NATY && w == NATW && h == NATH_) return;
    NATX = x; NATY = y; NATW = w; NATH_ = h; NATON = 1; NATH = H->cvNative(TAB, x, y, w, h);
}
static int NATSHOWN;   /* 게임이 첫 화면을 그림 (frames > 0) → 보임 */
static void seedEnv(void) { char q[PN]; rp(q, "session/seed.txt"); char *s = readA(q, NULL); if (s) { char v[40]; int i = 0; while (i < 39 && s[i] >= '0' && s[i] <= '9') { v[i] = s[i]; i++; } v[i] = 0; free(s); H->uRunEnv("JDH_RUN_SEED", v); } }
/* ▶ · 🐞 를 누른 순간 (JDH_EV_RUN) — 이 실행에만 들어갈 JDH_RUN_* */
static void onRun(void) {
    if (!H->uRunEnv || !projRoot()) return;
    H->cvShow(TAB, 1);
    char v[64], p[PN], q[PN];
    natPlace(0, 0, 0, 0, 0); NATSHOWN = 0;
    if (NATH) { snprintf(v, sizeof v, "%llu", (unsigned long long)NATH); H->uRunEnv("JDH_RUN_EMBED", v); }
    if (CT) { CT->pause = 0; CT->replaying = 0; CT->frames = 0; CT->magic = 0; CT->speed = SPEED; }
    H->uRunEnv("JDH_RUN_CTRL", CTLF);
    refStr(v, sizeof v); H->uRunEnv("JDH_RUN_REF", v);
    rp(p, "session"); mkdirs(p);
    rp(p, "session/rec.txt"); H->uRunEnv("JDH_RUN_REC", p);
    { snprintf(q, sizeof q, "%s/build/jdh", proj()); mkdirs(q); size_t L = strlen(q); snprintf(q + L, sizeof q - L, "/pcd.txt"); rmFile(q); H->uRunEnv("JDH_RUN_PCD", q); }   /* PageJaw 페이지 좌표 → LayerCake */
    H->uRunEnv("JDH_RUN_EDIT", EXPON ? "1" : NULL); H->uRunEnv("JDH_RUN_PLAYPAUSE", NULL);   /* 게임 화면 우클릭 = 오버레이 (시범적 기능) */
    MLSEEN = -1;
    if (SEEKGO) {   /* 시점 슬라이더: 처음부터 그 시각까지 빨리 감고 멈춤 */
        SEEKGO = 0;
        rp(q, "session/seek.txt"); H->uRunEnv("JDH_RUN_PLAY", q);
        snprintf(v, sizeof v, "%d", SEEKMS > 0 ? SEEKMS : 1); H->uRunEnv("JDH_RUN_PLAYTO", v); H->uRunEnv("JDH_RUN_PLAYPAUSE", "1");
        rp(q, "session/seekwork"); H->uRunEnv("JDH_RUN_DATA", q);
        H->uRunEnv("JDH_RUN_SNAP", NULL); seedEnv();
        snprintf(WHEN, sizeof WHEN, T("TS_GOING"), SEEKMS / 1000.0);
    } else if (LOADPT) {   /* 지점 불러오기 */
        double at = 0; ptInfo(LOADPT, &at, NULL, 0);
        ptPath(q, LOADPT, "inputs.txt"); H->uRunEnv("JDH_RUN_PLAY", q);
        snprintf(v, sizeof v, "%.1f", at); H->uRunEnv("JDH_RUN_PLAYTO", at > 0 ? v : NULL);
        ptPath(q, LOADPT, "work"); H->uRunEnv("JDH_RUN_DATA", q);
        H->uRunEnv("JDH_RUN_SNAP", NULL); seedEnv();
        snprintf(WHEN, sizeof WHEN, T("PT_REPLAY_N"), LOADPT); TLON = 0; TMAXMS = (int)at; NMT = 0; LOADPT = 0;
    } else {   /* 새 실행 = 새 기록 (처음 파일 상태 · 난수 씨를 함께 남김 — 지점 저장에 씀) */
        writeA(p, "", 0);
        H->uRunEnv("JDH_RUN_PLAY", NULL); H->uRunEnv("JDH_RUN_PLAYTO", NULL); H->uRunEnv("JDH_RUN_DATA", NULL);
        rp(q, "session/base"); delTree(q); H->uRunEnv("JDH_RUN_SNAP", q);
        char sb[32]; int n = snprintf(sb, sizeof sb, "%llu", rnd64()); rp(q, "session/seed.txt"); writeA(q, sb, (size_t)n);
        H->uRunEnv("JDH_RUN_SEED", sb);
        snprintf(WHEN, sizeof WHEN, "%s", T("RUNNING_DOTS")); TLON = 0; TMAXMS = 0; NMT = 0;
    }
    tmKill(TM_RESHOT); RUNNING = 1; MSGT[0] = 0; redraw(); if (OBJP) H->cvRedraw(OBJP);
}
static void edOff(void);
static int NOID; static unsigned OHASH;
static void objClear(void);
static void onRunEnd(void) {
    RUNNING = 0; NATSHOWN = 0; natPlace(0, 0, 0, 0, 0); WHEN[0] = 0;
    if (!PENDSEEK && !SEEKGO) { objClear(); }
    if (EDIT) { EDIT = 0; edOff(); }
    FREEC = 0; redraw(); if (OBJP) H->cvRedraw(OBJP);
}

/* ---- 그리기 도움 (누를 곳 표 · 단추 · 글) ---- */
typedef struct { int x, y, w, h, id; } Hit;
typedef struct { Hit h[160]; int n, hov, down; } HitTab;
static HitTab HTAB, HOBJ;
static void hitAdd(HitTab *t, int x, int y, int w, int h, int id) { if (t->n < 160) t->h[t->n++] = (Hit){ x, y, w, h, id }; }
static int hitAt(const HitTab *t, int x, int y) { for (int i = t->n - 1; i >= 0; i--) { const Hit *h = &t->h[i]; if (x >= h->x && y >= h->y && x < h->x + h->w && y < h->y + h->h) return h->id; } return 0; }
static const Hit *hitOf(const HitTab *t, int id) { for (int i = 0; i < t->n; i++) if (t->h[i].id == id) return &t->h[i]; return NULL; }
static JdhColor C(int k) { return H->color(k); }
static int LH = 18;
static void textIn(JdhCanvas *cv, int x, int y, int w, int h, const char *s, JdhColor col, int font, int center) {   /* 한 줄 · 세로 가운데 · 넘치면 잘림 */
    int tw = H->cvTextW(cv, s, font), lh = H->cvLineH(cv, font), tx = center && tw < w ? x + (w - tw) / 2 : x;
    H->cvClip(cv, x, y, w, h); H->cvText(cv, tx, y + (h - lh) / 2, s, col, font); H->cvClip(cv, 0, 0, -1, -1);
}
static int wrapText(JdhCanvas *cv, int x, int y, int w, int maxy, const char *s, JdhColor col, int font) {   /* 여러 줄 (\n · 넘치면 낱말 · 글자에서 줄바꿈) → 끝 y */
    int lh = H->cvLineH(cv, font); char line[1024];
    while (*s && y + lh <= maxy) {
        const char *e = s; int n = 0, lastSp = -1; const char *spAt = NULL;
        while (*e && *e != '\n') {
            int cl = 1; unsigned char c = (unsigned char)*e; if (c >= 0xF0) cl = 4; else if (c >= 0xE0) cl = 3; else if (c >= 0xC0) cl = 2;
            if (n + cl >= (int)sizeof line - 1) break;
            memcpy(line + n, e, (size_t)cl); line[n + cl] = 0;
            if (n && H->cvTextW(cv, line, font) > w) break;
            if (*e == ' ') { lastSp = n; spAt = e; }
            n += cl; e += cl;
        }
        if (*e && *e != '\n' && lastSp > 0) { n = lastSp; e = spAt + 1; }
        while (n && (line[n - 1] == '\r')) n--; line[n] = 0;
        H->cvText(cv, x, y, line, col, font); y += lh;
        s = e; if (*s == '\n') s++;
    }
    return y;
}
static void btn(JdhCanvas *cv, HitTab *t, int x, int y, int w, int h, int id, const char *label, int enabled, int on) {
    JdhColor fill = on ? C(JDH_C_ACCENT2) : (t->hov == id && enabled ? C(JDH_C_PANEL2) : C(JDH_C_PANEL));
    H->cvRound(cv, x, y, w, h, S(4), fill, C(JDH_C_LINE));
    textIn(cv, x + S(6), y, w - S(12), h, label, enabled ? C(JDH_C_TEXT) : C(JDH_C_DIM), JDH_F_UI, 1);
    if (enabled) hitAdd(t, x, y, w, h, id);
}
static void check(JdhCanvas *cv, HitTab *t, int x, int y, int w, int h, int id, const char *label, int on) {
    int b = S(14), by = y + (h - b) / 2;
    H->cvRound(cv, x, by, b, b, S(3), on ? C(JDH_C_ACCENT) : C(JDH_C_DEEP), C(JDH_C_LINE));
    if (on) { int xy[6] = { x + b * 2 / 9, by + b / 2, x + b * 4 / 9, by + b * 3 / 4, x + b * 7 / 9, by + b / 4 }; H->cvLineT(cv, xy[0], xy[1], xy[2], xy[3], S(2), C(JDH_C_BG)); H->cvLineT(cv, xy[2], xy[3], xy[4], xy[5], S(2), C(JDH_C_BG)); }
    textIn(cv, x + b + S(6), y, w - b - S(6), h, label, C(JDH_C_TEXT), JDH_F_UI, 0); hitAdd(t, x, y, w, h, id);
}
static void field(JdhCanvas *cv, HitTab *t, int x, int y, int w, int h, int id, const char *val, int enabled) {   /* 글 칸 (누르면 입력 상자) */
    H->cvFill(cv, x, y, w, h, enabled ? C(JDH_C_DEEP) : C(JDH_C_PANEL)); H->cvFrame(cv, x, y, w, h, t->hov == id && enabled ? C(JDH_C_ACCENT) : C(JDH_C_LINE));
    textIn(cv, x + S(4), y, w - S(8), h, val, enabled ? C(JDH_C_TEXT) : C(JDH_C_DIM), JDH_F_UI, 0); if (enabled) hitAdd(t, x, y, w, h, id);
}
typedef struct { int min, max, pos, on; } Sl;
static void slider(JdhCanvas *cv, HitTab *t, int x, int y, int w, int h, int id, const Sl *s, const double *ticks, int nt) {
    int cy = y + h / 2, x0 = x + S(6), x1 = x + w - S(6); H->cvFill(cv, x0, cy - S(2), x1 - x0, S(4), C(JDH_C_DEEP)); H->cvFrame(cv, x0, cy - S(2), x1 - x0, S(4), C(JDH_C_LINE));
    int rg = s->max - s->min; for (int i = 0; i < nt && rg > 0; i++) { int tx = x0 + (int)((ticks[i] - s->min) * (x1 - x0) / rg); if (tx >= x0 && tx <= x1) H->cvLine(cv, tx, cy + S(5), tx, cy + S(9), C(JDH_C_DIM)); }
    int px = rg > 0 ? x0 + (int)((long long)(s->pos - s->min) * (x1 - x0) / rg) : x0, r = S(6);
    H->cvEllipse(cv, px - r, cy - r, r * 2, r * 2, s->on ? (t->hov == id || t->down == id ? C(JDH_C_ACCENT) : C(JDH_C_TEXT)) : C(JDH_C_DIM), JDH_NOCOLOR);
    if (s->on) hitAdd(t, x, y, w, h, id);
}
static int slPos(const Hit *h, const Sl *s, int mx) { int x0 = h->x + S(6), x1 = h->x + h->w - S(6); if (x1 <= x0) return s->min; double f = (double)(mx - x0) / (x1 - x0); if (f < 0) f = 0; if (f > 1) f = 1; return s->min + (int)lround(f * (s->max - s->min)); }

/* ---- 매크로 (「매크로」 탭 · 파일 = 프로젝트/emulator/macros/N.txt (예전 = 설정 폴더) · 편집은 Dev. 편집기) ---- */
#define NMAC 5
static int MSEL = 0, MRECING = -1, MRUNNING = -1, MIDLE; static double MREC0; static char MERR[400]; static char *MTEXT; static int MSCR;
static void mredraw(void) { redraw(); }
static void macPath(char *o, int k) { pp(o, "macros/%d.txt", k + 1); }
static char *macLoad(int k) { if (!ROOT[0]) return NULL; char p[PN]; macPath(p, k); return readA(p, NULL); }
static void macName(int k, char *o, int on) {
    char *s = macLoad(k); snprintf(o, on, T("MAC_EMPTY_N"), k + 1);
    if (s && *s) { char *a = s; while (*a == ' ' || *a == '\t' || *a == '\r' || *a == '\n') a++;
        char nm[200] = ""; if ((a[0] == '/' && a[1] == '/') || a[0] == '#') { a += a[0] == '#' ? 1 : 2; while (*a == ' ') a++; int i = 0; while (a[i] && a[i] != '\n' && a[i] != '\r' && i < 60) { nm[i] = a[i]; i++; } nm[i] = 0; }
        snprintf(o, on, "%d.  %s", k + 1, nm[0] ? nm : "매크로"); }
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
    static McL *L; if (!L && !(L = malloc(600 * sizeof *L))) { snprintf(err, en, "out of memory"); return NULL; } int n = 0, lno = 0;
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
    char p[PN]; rp(p, "session/rec.txt"); char *s = readA(p, NULL); if (!s) return NULL;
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

static char *recToCode(double t0, double t1, int k);
static char *macCompile(const char *src, char *err, int en);
static void macShow(int k) { MSEL = k; free(MTEXT); MTEXT = macLoad(k); MSCR = 0; MERR[0] = 0; mredraw(); }
static int macCheck(void) {
    if (!MTEXT || !*MTEXT) { snprintf(MERR, sizeof MERR, "%s", T("MAC_EMPTY")); return 0; }
    char err[240]; char *c = macCompile(MTEXT, err, sizeof err); if (!c) { snprintf(MERR, sizeof MERR, "%s", err); return 0; }
    free(c); snprintf(MERR, sizeof MERR, "%s", T("MAC_OK")); return 1;
}
static void macOpen(void) {   /* 편집기 탭으로 (없으면 틀을 씀) — Ctrl+S 로 저장하면 이 탭에 반영 (JDH_EV_SAVE) */
    if (!projRoot()) { H->uStatus(T("OPEN_PROJECT")); return; }
    char p[PN]; pp(p, "macros"); mkdirs(p); macPath(p, MSEL);
    if (!exists(p)) { const char *t = T("MAC_TPL"); size_t L = strlen(t); char *o = malloc(L + 2), *d = o; for (const char *q = t; *q; q++) if (*q != '\r') *d++ = *q; *d++ = '\n'; *d = 0; writeA(p, o, (size_t)(d - o)); free(o); macShow(MSEL); }
    if (H->uOpen) H->uOpen(p);
}
static void macRun(int k) {
    if (MRUNNING == k && live()) { CT->macroStop++; MRUNNING = -1; H->uStatus(T("MAC_STOPPED")); mredraw(); return; }
    if (!live()) { snprintf(MERR, sizeof MERR, "%s", T("MAC_NEEDRUN")); mredraw(); return; }
    char *s = macLoad(k); if (!s) { snprintf(MERR, sizeof MERR, "%s", T("MAC_EMPTY")); mredraw(); return; }
    char err[240]; char *c = macCompile(s, err, sizeof err); free(s);
    if (!c) { snprintf(MERR, sizeof MERR, "%s", err); mredraw(); return; }
    size_t L = strlen(c); if (L > sizeof CT->macro - 1) L = sizeof CT->macro - 1;
    memcpy(CT->macro, c, L); CT->macro[L] = 0; free(c); __sync_synchronize(); CT->macroSeq++;
    MRUNNING = k; MIDLE = 0; stf(T("MAC_RUN_N"), k + 1);
    if (NMT < 64) MTICK[NMT++] = CT->vt;   /* 시점 슬라이더에 매크로 시작 눈금 */
    mredraw();
}
static void macRec(int k) {
    if (MRECING == k) {   /* 녹화 끝 */
        double t1 = live() ? CT->vt : MREC0; MRECING = -1;
        char *code = recToCode(MREC0, t1, k);
        if (code) { char p[PN]; pp(p, "macros"); mkdirs(p); macPath(p, k); writeA(p, code, strlen(code)); free(code); }
        macShow(k); snprintf(MERR, sizeof MERR, "%s", T("REC_SAVED")); mredraw(); return;
    }
    if (!live()) { snprintf(MERR, sizeof MERR, "%s", T("REC_NEEDRUN")); mredraw(); return; }
    MRECING = k; MREC0 = CT->vt; macShow(k); snprintf(MERR, sizeof MERR, "%s", T("RECORDING")); mredraw();
}
static void macIdle(void) {   /* 매크로가 끝났으면 「중지」 → 「실행」 */
    int run = live() && CT->macroRun; if (MRUNNING >= 0 && !run && live()) { if (++MIDLE > 3) { MRUNNING = -1; MIDLE = 0; mredraw(); } } else MIDLE = 0;
}
/* 왼쪽 칸 (실행 창 옆 · 「매크로」 단추로 켜고 끔): 줄마다 ▸ 펼치기 · 이름 (고르기) · ▶ 실행 / ■ 중지 · ● 녹화 — 명령 줄과 명령어 도움말은 펼칠 때만 */
#define MW 240
static int MACON, MEXP[NMAC], MHELP, MPS, MPSMAX, MWV = MW, MSPX;   /* MWV = 매크로 칸 너비 (경계 끌기) · MSPX = 끌기 시작 x 와 너비 차 */
enum { W_MX = 100, W_MN = 110, W_MR = 120, W_MC = 130, W_MO = 140, W_MK = 150, W_MH = 160, W_MPANE = 161, W_MSPL = 162 };
static int BT_Y0 = -1, BT_Y1;   /* 매크로 칸: 이 세로 범위를 넘는 단추는 그리지 않음 (단추 그리기는 자르기를 따르지 않음) */
static void btnTab(JdhCanvas *cv, int x, int y, int w, int h, int id, const char *label, int enabled, int on);
static void drawMacSide(JdhCanvas *cv, int x0, int y0, int pw, int ph) {
    HitTab *t = &HTAB; int n0 = t->n, bot = y0 + ph;
    H->cvFill(cv, x0, y0, pw, ph, C(JDH_C_PANEL)); H->cvFrame(cv, x0, y0, pw, ph, C(JDH_C_LINE));
    hitAdd(t, x0, y0, pw, ph, W_MPANE);
    int x = x0 + S(8), cw = pw - S(16), y = y0 + S(8) - MPS, cl = H->cvLineH(cv, JDH_F_CODE);
    H->cvClip(cv, x0 + 1, y0 + 1, pw - 2, ph - 2); BT_Y0 = y0 + 1; BT_Y1 = bot - 1;
    H->cvText(cv, x, y + S(4), T("MAC_SIDE"), C(JDH_C_TEXT), JDH_F_BOLD); y += S(28);
    if (!projRoot()) { y = wrapText(cv, x, y, cw, bot, T("OPEN_PROJECT"), C(JDH_C_DIM), JDH_F_UI); }
    else for (int i = 0; i < NMAC; i++) {
        char nm[200]; macName(i, nm, sizeof nm); int bw = S(34), nw = cw - S(26) - S(4) - 2 * (bw + S(4));
        btnTab(cv, x, y, S(26), S(28), W_MX + i, MEXP[i] ? "\xE2\x96\xBE" : "\xE2\x96\xB8", 1, MEXP[i]);
        btnTab(cv, x + S(30), y, nw, S(28), W_MN + i, nm, 1, i == MSEL);
        btnTab(cv, x + S(30) + nw + S(4), y, bw, S(28), W_MR + i, MRUNNING == i ? "\xE2\x96\xA0" : "\xE2\x96\xB6", 1, MRUNNING == i);
        btnTab(cv, x + S(30) + nw + S(8) + bw, y, bw, S(28), W_MC + i, MRECING == i ? "\xE2\x96\xA0" : "\xE2\x97\x8F", 1, MRECING == i);
        y += S(32);
        if (MEXP[i]) {   /* 펼침: 그 매크로의 명령 줄 (12 줄까지) + 편집기로 열기 · 검사 */
            char *src = macLoad(i); const char *q = src && *src ? src : T("MAC_EMPTY"); int nl = 1; for (const char *e = q; *e; e++) if (*e == '\n') nl++; if (nl > 12) nl = 12;
            int bh = nl * cl + S(8); H->cvFill(cv, x, y, cw, bh, C(JDH_C_DEEP)); H->cvFrame(cv, x, y, cw, bh, C(JDH_C_LINE));
            int yy = y + S(4), top = y < y0 ? y0 : y, cb = y + bh > bot ? bot : y + bh; if (cb > top) H->cvClip(cv, x + 1, top, cw - 2, cb - top);
            for (int ln = 0; *q && ln < nl; ln++) { const char *e = strchr(q, '\n'); size_t L = e ? (size_t)(e - q) : strlen(q); char b[400]; if (L > 399) L = 399; memcpy(b, q, L); b[L] = 0; if (L && b[L - 1] == '\r') b[L - 1] = 0;
                H->cvText(cv, x + S(6), yy, b, src && *src ? C(JDH_C_CODE) : C(JDH_C_DIM), JDH_F_CODE); yy += cl; q = e ? e + 1 : q + L; }
            free(src); H->cvClip(cv, x0 + 1, y0 + 1, pw - 2, ph - 2); y += bh + S(4);
            btnTab(cv, x, y, cw * 3 / 5 - S(2), S(26), W_MO + i, T("MAC_OPEN"), 1, 0);
            btnTab(cv, x + cw * 3 / 5 + S(2), y, cw - cw * 3 / 5 - S(2), S(26), W_MK + i, T("MAC_CHECK"), 1, 0); y += S(32);
        }
    }
    if (MERR[0]) y = wrapText(cv, x, y + S(2), cw, y + S(2) + LH * 4, MERR, C(JDH_C_ACCENT), JDH_F_UI) + S(6);
    if (projRoot()) { char hb[120]; snprintf(hb, sizeof hb, "%s  %s", MHELP ? "\xE2\x96\xBE" : "\xE2\x96\xB8", T("MAC_HELPT")); btnTab(cv, x, y, cw, S(26), W_MH, hb, 1, MHELP); y += S(32);
        if (MHELP) y = wrapText(cv, x, y, cw, y + LH * 60, T("MAC_HELP"), C(JDH_C_DIM), JDH_F_UI) + S(6); }
    H->cvClip(cv, 0, 0, -1, -1); BT_Y0 = -1;
    MPSMAX = y + MPS - bot + S(8); if (MPSMAX < 0) MPSMAX = 0; if (MPS > MPSMAX) MPS = MPSMAX;
    int k = n0 + 1; for (int m = n0 + 1; m < t->n; m++) { Hit *h = &t->h[m]; if (h->y < y0 || h->y + h->h > bot) continue; t->h[k++] = *h; } t->n = k;   /* 칸 밖으로 넘긴 단추는 누를 수 없게 */
}
static int macAct(int k) {   /* 왼쪽 칸 단추 → 1 = 처리함 */
    if (k == W_MPANE) return 1;
    if (k >= W_MX && k < W_MX + NMAC) { MEXP[k - W_MX] ^= 1; return 1; }
    if (k >= W_MN && k < W_MN + NMAC) { macShow(k - W_MN); return 1; }
    if (k >= W_MR && k < W_MR + NMAC) { macRun(k - W_MR); return 1; }
    if (k >= W_MC && k < W_MC + NMAC) { macRec(k - W_MC); return 1; }
    if (k >= W_MO && k < W_MO + NMAC) { macShow(k - W_MO); macOpen(); return 1; }
    if (k >= W_MK && k < W_MK + NMAC) { macShow(k - W_MK); macCheck(); return 1; }
    if (k == W_MH) { MHELP ^= 1; return 1; }
    return 0;
}

/* ---- 편집 (시범적 기능) — 실행기의 편집 채널 (cmd → reply) 로 고르기 · 옮기기 · 자유 시점 · 오른쪽 칸 ---- */
#define PW 262   /* 오른쪽 칸 폭 (배율 전) */
enum { W_BT = 1, W_TSL = 20, W_TSEC, W_TOOL = 30, W_EE = 40, W_APPLY = 60, W_GOTO, W_COPY, W_PATCH, W_ML, W_PCD, W_CAM, W_CAMOFF, W_ETB = 70, W_ET = 80, W_TBR = 90, W_TBRM, W_TBRE = 92, W_TBRSAVE = 96 };
static char SEL[128], SELKIND[16], SELFILE[260], SELLAB[700]; static int SELLINE, SELHB, EDSEQ = -1, TOOLCUR; static double SV[12], CAMV[7]; static int CAMON;
static char EE[12][40], ETX[3][40], TBRE[3][16] = { "4", "0.5", "1" }, TSECT[32] = "0.0", TTOT[64];
static int EEDIS[3], PCDON, TBRON, TBRM, ASKF; static double PCDM[3];
static Sl ETB[4] = { { 0, 360, 180, 1 }, { 0, 178, 89, 1 }, { 0, 1000, 500, 1 }, { 10, 120, 60, 1 } };
static Sl TSL = { 0, 0, 0, 0 }; static int TDRAG;
static const char *NL_ =
#ifdef _WIN32
    "\r\n";
#else
    "\n";
#endif
static int pcdNow(void) {
    if (!PCDON || strcmp(SELKIND, "2d")) return 0;
    char r[256]; if (!ctlCmd("pcd", r, sizeof r)) return 0; double m[6]; int on = 0;
    if (sscanf(r, "ok\t%d\t%lf\t%lf\t%lf\t%lf\t%lf\t%lf", &on, &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) != 7 || !on || fabs(m[4]) < 1e-9) return 0;
    PCDM[0] = m[3]; PCDM[1] = m[4]; PCDM[2] = m[5]; return 1;
}
static double getNum(const char *t, int *ok) { char *z; double v = strtod(t, &z); while (*z == ' ') z++; if (z == t || *z) *ok = 0; return v; }
static void numW(char *o, double v) { snprintf(o, 40, "%g", fabs(v) < 1e-9 ? 0 : round(v * 1e4) / 1e4); }
static void tbrSend(void) {
    char r[128]; if (!TBRON) { ctlCmd("terbrush off", r, sizeof r); return; }
    static const char *M[7] = {"raise", "lower", "flatten", "smooth", "paint", "cavecut", "cavefill"}; int m = TBRM; if (m < 0 || m > 6) m = 0;
    int ok = 1; double rad = getNum(TBRE[0], &ok), st = getNum(TBRE[1], &ok), ly = getNum(TBRE[2], &ok);
    if (!ok || !(rad > 0) || st < 0) { H->uStatus(T("ED_TBRBAD")); ctlCmd("terbrush off", r, sizeof r); return; }
    char c[160]; snprintf(c, sizeof c, "terbrush %s %g %g %d", M[m], rad, st > 1 ? 1 : st, ly < 1 ? 1 : (int)ly); ctlCmd(c, r, sizeof r);
    if (!strncmp(r, "err", 3)) H->uStatus(r);
}
static void tbrSave(void) {
    const char *pj = proj(); if (!*pj) { H->uStatus(T("ED_TBRNOPJ")); return; }
    char L[4096]; if (!ctlCmd("terlist", L, sizeof L)) { H->uStatus(T("NOT_RUNNING")); return; }
    char dir[PN]; pjoin(dir, pj, "terrain"); mkdirs(dir);
    char code[8192]; int n = 0, cnt = 0; code[0] = 0;
    for (char *ln = strchr(L, '\n'); ln; ln = strchr(ln, '\n')) { ln++; char id[200]; int k = 0; while (ln[k] && ln[k] != '\t' && ln[k] != '\n' && k < 199) { id[k] = ln[k]; k++; } id[k] = 0; if (!id[0]) continue;
        char c[1400], r[2048]; snprintf(c, sizeof c, "tersave %s %s", id, dir); ctlCmd(c, r, sizeof r);
        if (strncmp(r, "ok", 2)) { H->uStatus(r); return; }
        for (char *q = strchr(r, '\t'); q && n < (int)sizeof code - 600; q = strchr(q, '\t')) { q++; char *e = strchr(q, '\t'); int len = e ? (int)(e - q) : (int)strlen(q); n += snprintf(code + n, sizeof code - n, "%.*s%s", len, q, NL_); }
        cnt++; }
    if (!cnt) { H->uStatus(T("ED_TBRNONE")); return; }
    if (H->uClipSet) H->uClipSet(code); H->uLog(code); H->uStatus(T("ED_TBRSAVED"));
}
static void edTools(void) {   /* 고른 도구 = 눌린 모양 */
    char r[256]; ctlCmd("state", r, sizeof r); char *f[8]; int n = 0; for (char *q = r; q && n < 8; ) { f[n++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
    const char *tool = n > 2 ? f[2] : "move"; TOOLCUR = !strcmp(tool, "rot") ? 1 : !strcmp(tool, "scale") ? 2 : !strcmp(tool, "pivot") ? 3 : 0;
}
static void edRefresh(int force) {   /* 실행기 상태 → 칸 (바뀌었을 때만 · 입력 상자로 고치는 칸은 그대로) */
    char r[512]; if (!ctlCmd("state", r, sizeof r)) return;
    char *f[8]; int n = 0; for (char *q = r; q && n < 8; ) { f[n++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
    if (n < 6) return; int seq = atoi(f[4]); if (!force && seq == EDSEQ) return; EDSEQ = seq;
    snprintf(SEL, sizeof SEL, "%s", f[3]); CAMON = atoi(f[5]); edTools();
    if (SEL[0]) {
        char q[200], a[1024]; snprintf(q, sizeof q, "info %s", SEL); ctlCmd(q, a, sizeof a);
        char *ln = strchr(a, '\n'); char *g[20]; int m = 0; for (char *z = ln ? ln + 1 : a; z && m < 20; ) { g[m++] = z; z = strchr(z, '\t'); if (z) *z++ = 0; }
        if (m >= 14) {
            snprintf(SELKIND, sizeof SELKIND, "%s", g[1]); snprintf(SELFILE, sizeof SELFILE, "%s", g[11]); SELLINE = atoi(g[12]);
            SELHB = m >= 18 && atoi(g[14]);
            double v[12] = {atof(g[2]), atof(g[3]), atof(g[4]), atof(g[8]), atof(g[9]), atof(g[10]), atof(g[5]), atof(g[6]), atof(g[7]), SELHB ? atof(g[15]) : 0, SELHB ? atof(g[16]) : 0, SELHB ? atof(g[17]) : 0}; memcpy(SV, v, sizeof v);
            int pc = pcdNow(); if (pc) { v[0] = round(PCDM[0] + PCDM[1] * v[0]); v[1] = round(PCDM[2] - PCDM[1] * v[1]); }   /* 페이지 좌표 (정수 px) */
            for (int k = 0; k < 12; k++) if (ASKF != W_EE + k) { if (k >= 9 && !SELHB) EE[k][0] = 0; else numW(EE[k], v[k]); }
            for (int k = 9; k < 12; k++) EEDIS[k - 9] = !(SELHB && !(k == 11 && !strcmp(SELKIND, "2d")));
            char gp[128]; snprintf(gp, sizeof gp, "%s", g[13]);
            char fmt[300]; snprintf(fmt, sizeof fmt, "%s", T("ED_SEL"));
            snprintf(SELLAB, sizeof SELLAB, fmt, SEL, !strcmp(g[1], "group") ? T("ED_K_GROUP") : !strcmp(g[1], "3d") ? "3D" : "2D", g[11][0] ? g[11] : "-", SELLINE, gp[0] ? gp : "-");
        } else { SEL[0] = 0; }
    }
    if (!SEL[0]) { snprintf(SELLAB, sizeof SELLAB, "%s", T("ED_NOSEL")); for (int k = 0; k < 12; k++) EE[k][0] = 0; SELHB = 0; EEDIS[0] = EEDIS[1] = EEDIS[2] = 1; }
    char c[256]; if (ctlCmd("cam get", c, sizeof c) && !strncmp(c, "ok\t", 3)) {
        sscanf(c + 3, "%lf\t%lf\t%lf\t%lf\t%lf\t%lf\t%lf", &CAMV[0], &CAMV[1], &CAMV[2], &CAMV[3], &CAMV[4], &CAMV[5], &CAMV[6]);
        double v[3] = {CAMV[0] - CAMV[3], CAMV[1] - CAMV[4], CAMV[2] - CAMV[5]}, d = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (d < 1e-9) d = 1e-9;
        double yaw = atan2(v[0], v[2]) * 180 / M_PI, pit = asin(v[1] / d) * 180 / M_PI;
        if (TAB && HTAB.down < W_ETB) { ETB[0].pos = (int)round(yaw + 180); ETB[1].pos = (int)round(pit + 89); ETB[2].pos = (int)round(log(d / 0.5) / log(1000) * 1000); ETB[3].pos = (int)round(CAMV[6]); }
        for (int k = 0; k < 4; k++) { if (ETB[k].pos < ETB[k].min) ETB[k].pos = ETB[k].min; if (ETB[k].pos > ETB[k].max) ETB[k].pos = ETB[k].max; }
        for (int k = 0; k < 3; k++) if (ASKF != W_ET + k) numW(ETX[k], CAMV[3 + k]);
    }
    redraw();
}
static void edCamSend(void) {   /* 슬라이더 · 바라보는 곳 → 자유 시점 */
    double yaw = (ETB[0].pos - 180) * M_PI / 180, pit = (ETB[1].pos - 89) * M_PI / 180;
    double d = 0.5 * pow(1000, ETB[2].pos / 1000.0), fov = (double)ETB[3].pos;
    int ok = 1; double at[3]; for (int k = 0; k < 3; k++) at[k] = getNum(ETX[k], &ok); if (!ok) { H->uStatus(T("ED_BADNUM")); return; }
    char c[300], r[128]; snprintf(c, sizeof c, "cam on %.6g %.6g %.6g %.6g %.6g %.6g %.6g", at[0] + d * cos(pit) * sin(yaw), at[1] + d * sin(pit), at[2] + d * cos(pit) * cos(yaw), at[0], at[1], at[2], fov);
    ctlCmd(c, r, sizeof r); edRefresh(1);
}
static void edApply(void) {   /* 칸의 값 → 실행 중인 오브젝트 */
    if (!SEL[0]) return; int ok = 1; double v[12]; for (int k = 0; k < 9; k++) v[k] = getNum(EE[k], &ok);
    if (ok && pcdNow()) { v[0] = (v[0] - PCDM[0]) / PCDM[1]; v[1] = (PCDM[2] - v[1]) / PCDM[1]; double px = round(PCDM[0] + PCDM[1] * SV[0]), py = round(PCDM[2] - PCDM[1] * SV[1]);   /* 페이지 px → 게임 좌표 (그대로 둔 칸은 바꾸지 않음) */
        if (fabs(getNum(EE[0], &ok) - px) < 0.5) v[0] = SV[0]; if (fabs(getNum(EE[1], &ok) - py) < 0.5) v[1] = SV[1]; }
    for (int k = 9; k < 12; k++) v[k] = SELHB && !EEDIS[k - 9] ? getNum(EE[k], &ok) : SV[k];
    if (!ok) { H->uStatus(T("ED_BADNUM")); return; }
    static const char *W[4] = {"pos", "rot", "scale", "cml"}; char c[300], r[300], er[300] = "";
    for (int i = 0; i < 4; i++) { if (i == 3 && !SELHB) continue; if (i == 2 && !strcmp(SELKIND, "group")) continue; if (fabs(v[i * 3] - SV[i * 3]) + fabs(v[i * 3 + 1] - SV[i * 3 + 1]) + fabs(v[i * 3 + 2] - SV[i * 3 + 2]) < 1e-12) continue;
        snprintf(c, sizeof c, "set %s %s %.9g %.9g %.9g", SEL, W[i], v[i * 3], v[i * 3 + 1], v[i * 3 + 2]); ctlCmd(c, r, sizeof r);
        if (!strncmp(r, "err ", 4)) snprintf(er, sizeof er, "%s", r + 4); }
    if (er[0]) H->uStatus(er); edRefresh(1);
}
static int edAbs(char *o) {   /* 만든 파일의 전체 경로 */
    const char *pj = proj(); if (!SELFILE[0] || !*pj) return 0;
    if (SELFILE[0] == '/' || SELFILE[0] == '\\' || (SELFILE[0] && SELFILE[1] == ':')) snprintf(o, PN, "%s", SELFILE); else pjoin(o, pj, SELFILE);
    return exists(o);
}
static int lineStart(const char *t, int line) { int p = 0, l = 1; while (t[p] && l < line) { if (t[p] == '\r' && t[p + 1] == '\n') p++; if (t[p] == '\n' || t[p] == '\r') l++; p++; } return p; }
static int lineEnd(const char *t, int p) { while (t[p] && t[p] != '\n' && t[p] != '\r') p++; return p; }
static const char *NOSET[] = {".setModelPos(", ".setRotation(", ".setModelScale(", ".setObjPos(", ".setObjScale(", ".setCenter("};
static int edLine(const char *t) {   /* 만든 줄 — 기록된 줄에 "id" 가 없으면 (코드를 고쳐 줄이 밀림) 가장 가까운, "id" 를 만드는 줄 */
    char idq[140], asq[150]; snprintf(idq, sizeof idq, "\"%s\"", SEL); snprintf(asq, sizeof asq, "as (%s)", idq);
    int a = lineStart(t, SELLINE), b = lineEnd(t, a); const char *f = strstr(t + a, idq); if (f && f < t + b && t[a]) return SELLINE;
    int best = 0, bd = 1 << 30;
    for (int ln = 1, p = 0; t[p] || p == 0; ln++) {
        int e = lineEnd(t, p); const char *g = strstr(t + p, idq); const char *as = strstr(t + p, asq);
        if (g && g < t + e) { int mk = (as && as < t + e); if (!mk) { const char *d = strstr(t + p, ".set"); mk = d && d < g; for (int z = 0; z < 6 && mk; z++) { const char *x = strstr(t + p, NOSET[z]); if (x && x < t + e) mk = 0; } }
            if (mk && abs(ln - SELLINE) < bd) { bd = abs(ln - SELLINE); best = ln; } }
        if (!t[e]) break; p = e + ((t[e] == '\r' && t[e + 1] == '\n') ? 2 : 1);
    }
    return best;
}
static int edGoto(void) {   /* 만든 줄을 편집기에 */
    char p[PN]; if (!SEL[0] || !edAbs(p)) { H->uStatus(T("ED_NOFILE")); return 0; }
    if (!H->uOpen(p)) return 0; char *t = H->uText(); if (!t) return 0;
    int ln = edLine(t); if (!ln) { H->free(t); H->uStatus(T("ED_NOFILE")); return 0; } SELLINE = ln;
    int a = lineStart(t, SELLINE), b = lineEnd(t, a); H->free(t); H->uSelect(a, b); return 1;
}
static void edAlias(const char *lib, const char *def, char *o, int on) {   /* Use <lib> call <별칭>; (만든 파일에서) */
    snprintf(o, on, "%s", def); char p[PN]; if (!edAbs(p)) return; char *s = readA(p, NULL); if (!s) return;
    char pat[64]; snprintf(pat, sizeof pat, "Use %s call ", lib); char *q = strstr(s, pat);
    if (q) { q += strlen(pat); int i = 0; while (i < on - 1 && (isalnum((unsigned char)q[i]) || q[i] == '_')) { o[i] = q[i]; i++; } if (i) o[i] = 0; }
    free(s);
}
static int edCenter(char *o, int on, const char *nl) {   /* 피벗 (3D) = jook.setCenter 줄 · 0 이면 없음 */
    if (!SELHB || !strcmp(SELKIND, "2d") || fabs(SV[9]) + fabs(SV[10]) + fabs(SV[11]) < 1e-9) return 0; char a[40]; edAlias("jook", "jook", a, sizeof a);
    return snprintf(o, on, "%s.setCenter(\"%s\", [%g, %g, %g]);%s", a, SEL, SV[9], SV[10], SV[11], nl);
}
static int edCode(char *o, int on, const char *nl) {   /* 지금 값을 줄 코드로 */
    if (!SEL[0]) return 0; char a[40]; double *v = SV; int n = 0;
    if (!strcmp(SELKIND, "2d")) {
        char d2[40]; edAlias("DisPlayer", "", d2, sizeof d2); if (!d2[0]) edAlias("obJector", "dis", d2, sizeof d2); snprintf(a, sizeof a, "%s", d2);
        n += snprintf(o + n, on - n, "%s.setObjPos(\"%s\", [%g, %g]);%s%s.setObjScale(\"%s\", [%g, %g]);%s", a, SEL, v[0], v[1], nl, a, SEL, v[6], v[7], nl);
        if (fabs(v[5]) > 1e-9) n += snprintf(o + n, on - n, "// %s: %g°%s", "angle", v[5], nl);
        if (SELHB && fabs(v[9]) + fabs(v[10]) > 1e-9) { edAlias("colliders", "col", a, sizeof a); n += snprintf(o + n, on - n, "%s.setCenter(\"%s\", [%g, %g]);%s", a, SEL, v[9], v[10], nl); }
        return n;
    }
    edAlias("obJector", "oje", a, sizeof a);
    n += snprintf(o + n, on - n, "%s.setModelPos(\"%s\", [%g, %g, %g]);%s%s.setRotation(\"%s\", [%g, %g, %g]);%s", a, SEL, v[0], v[1], v[2], nl, a, SEL, v[3], v[4], v[5], nl);
    if (strcmp(SELKIND, "group")) n += snprintf(o + n, on - n, "%s.setModelScale(\"%s\", [%g, %g, %g]);%s", a, SEL, v[6], v[7], v[8], nl);
    n += edCenter(o + n, on - n, nl);
    return n;
}
static void edCopy(void) { char c[1024]; if (!edCode(c, sizeof c, NL_)) return; if (H->uClipSet) H->uClipSet(c); H->uStatus(T("ED_COPIED")); }
/* 「코드에 적용」: 만든 줄이 setCube · setSphere ([숫자…] 꼴) 면 그 칸을 바꿈 · 같은 id 의 jook.setBox · setBall 의 위치도 · 돌림은 바로 아래 setRotation 줄 (없으면 넣음)
 *   그 밖 (묶음 · 모델 · 2D …) = 만든 줄 바로 아래에 「코드로 복사」 의 줄을 넣음 (이미 있으면 바꿈) · 되돌리기 한 번 */
static int brNum(const char *t, int p, int *e) {   /* t[p] = '[' 이고 안이 숫자 · 쉼표 뿐이면 1 · *e = ']' 다음 */
    if (t[p] != '[') return 0; int q = p + 1; while (t[q] && t[q] != ']') { if (!strchr("0123456789.-+eE, \t", t[q])) return 0; q++; } if (t[q] != ']') return 0; *e = q + 1; return 1;
}
static void headOf(const char *t, int p, int e, char *hd) { int q = p; while (q < e && t[q] != '(') q++; int hn = q < e ? (q - p < 79 ? q - p : 79) : 0; memcpy(hd, t + p, (size_t)hn); hd[hn] = 0; }
/* 2D: 만든 줄이 dis.setObject([x, y], "id", [w, h], …) · setObjCyl([x, y], "id", r, …) 면 그 숫자를 바로 고침 · 돌림은 바로 아래 rotateObj 줄 (없으면 넣음 · 0 이면 지움) */
static int edPatch2D(void) {
    if (strcmp(SELKIND, "2d")) return 0;
    char *t = H->uText(); if (!t) return 0; size_t L = strlen(t); const char *nl = strstr(t, "\r\n") ? "\r\n" : "\n";
    int a0 = lineStart(t, SELLINE), a1 = lineEnd(t, a0); char hd[80]; headOf(t, a0, a1, hd);
    int kind = strstr(hd, ".setObject") && !strstr(hd, ".setObjectAs") ? 1 : strstr(hd, ".setObjCyl") ? 2 : 0;
    char idq[140]; snprintf(idq, sizeof idq, "\"%s\"", SEL); const char *fid = strstr(t + a0, idq);
    int q = a0; while (q < a1 && t[q] != '(') q++; q++; while (q < a1 && t[q] == ' ') q++;
    int b1, b2; if (!kind || !fid || fid >= t + a1 || !brNum(t, q, &b1)) { H->free(t); return 0; }
    int r = (int)(fid - t) + (int)strlen(idq); while (r < a1 && (t[r] == ',' || t[r] == ' ')) r++;
    int sz0 = r, sz1 = -1; if (kind == 1 && brNum(t, r, &b2)) sz1 = b2; else if (kind == 2) { int e = r; while (e < a1 && strchr("0123456789.-+eE", t[e])) e++; if (e > r) sz1 = e; }
    char *o = malloc(L + 4096); size_t on = 0; double *v = SV; char nb[200];
    memcpy(o, t, (size_t)q); on = (size_t)q; on += (size_t)snprintf(o + on, 200, "[%g, %g]", v[0], v[1]);
    memcpy(o + on, t + b1, (size_t)(sz0 - b1)); on += (size_t)(sz0 - b1);
    if (sz1 > 0) { if (kind == 1) on += (size_t)snprintf(o + on, 200, "[%g, %g]", v[6], v[7]); else on += (size_t)snprintf(o + on, 200, "%g", v[6] / 2); } else sz1 = sz0;
    int e = a1, nx = e; if (t[nx] == '\r' && t[nx + 1] == '\n') nx += 2; else if (t[nx]) nx++;
    memcpy(o + on, t + sz1, (size_t)(nx - sz1)); on += (size_t)(nx - sz1);
    char rq[200]; snprintf(rq, sizeof rq, ".rotateObj(%s", idq);   /* 바로 아래의 같은 id rotateObj 줄은 지우고 다시 씀 */
    int z = nx; { int ze = lineEnd(t, z); const char *g = strstr(t + z, rq); if (g && g < t + ze) { z = ze; if (t[z] == '\r' && t[z + 1] == '\n') z += 2; else if (t[z]) z++; } }
    if (fabs(v[5]) > 1e-9) { char al[40]; edAlias("DisPlayer", "", al, sizeof al); if (!al[0]) snprintf(al, sizeof al, "dis"); int ind = 0; while (t[a0 + ind] == ' ' || t[a0 + ind] == '\t') ind++;
        if (nx == e) { memcpy(o + on, nl, strlen(nl)); on += strlen(nl); } memcpy(o + on, t + a0, (size_t)ind); on += (size_t)ind; on += (size_t)snprintf(o + on, 300, "%s.rotateObj(%s, %g, 0);%s", al, idq, v[5], nl); }
    memcpy(o + on, t + z, L - (size_t)z); on += L - (size_t)z; o[on] = 0; (void)nb;
    H->uSetText(o); char *t2 = H->uText(); if (t2) { int a = lineStart(t2, SELLINE); H->uSelect(a, lineEnd(t2, a)); H->free(t2); } H->uStatus(T("ED_PATCHED"));
    free(o); H->free(t); return 1;
}
static void edPatch(void) {
    if (!SEL[0]) return; if (!edGoto()) return;
    if (edPatch2D()) return;
    char *t = H->uText(); if (!t) return; size_t L = strlen(t);
    const char *nl = strstr(t, "\r\n") ? "\r\n" : "\n";
    char *o = malloc(L + 8192); size_t on = 0;
    char idq[140]; snprintf(idq, sizeof idq, "\"%s\"", SEL);
    double *v = SV; int a0 = lineStart(t, SELLINE), a1 = lineEnd(t, a0), changed = 0, simple = 0;
    if (!strcmp(SELKIND, "3d")) { const char *f = strstr(t + a0, idq); char hd[80]; headOf(t, a0, a1, hd); if (f && f < t + a1 && hd[0]) simple = strstr(hd, ".setCube") ? 1 : strstr(hd, ".setSphere") ? 2 : 0; }
    for (int ln = 1, p = 0; p <= (int)L; ln++) {   /* 줄마다 복사 · 고칠 줄은 바꿔 씀 */
        int e = lineEnd(t, p), nx = e; if (t[nx] == '\r' && t[nx + 1] == '\n') nx += 2; else if (t[nx]) nx++;
        int done = 0;
        if (simple) {
            const char *f = strstr(t + p, idq); int has = f && f < t + e; char hd[80]; headOf(t, p, e, hd);
            int kind = !has ? 0 : strstr(hd, ".setCube") ? 1 : strstr(hd, ".setSphere") ? 2 : strstr(hd, ".setBox") ? 3 : strstr(hd, ".setBall") ? 4 : 0;
            int q = p; while (q < e && t[q] != '(') q++;
            int b1, b2; q++; while (q < e && t[q] == ' ') q++;
            if (kind && brNum(t, q, &b1)) {
                char nb[200]; memcpy(o + on, t + p, (size_t)(q - p)); on += (size_t)(q - p);
                on += (size_t)snprintf(o + on, 200, "[%g, %g, %g]", v[0], v[1], v[2]);
                int r = b1; while (r < e && (t[r] == ',' || t[r] == ' ')) o[on++] = t[r++];
                if ((kind == 1 || kind == 3) && brNum(t, r, &b2)) { on += (size_t)snprintf(o + on, 200, "[%g, %g, %g]", v[6], v[7], v[8]); r = b2; }
                else if (kind == 2 && brNum(t, r, &b2) && fabs(v[6] - v[7]) < 1e-9 && fabs(v[7] - v[8]) < 1e-9) { on += (size_t)snprintf(o + on, 200, "[%g]", v[6]); r = b2; }
                (void)nb; memcpy(o + on, t + r, (size_t)(nx - r)); on += (size_t)(nx - r); done = 1; changed++;
            }
        }
        if (!done) { memcpy(o + on, t + p, (size_t)(nx - p)); on += (size_t)(nx - p); }
        if (ln == SELLINE) {   /* 만든 줄 바로 아래: setRotation (simple) · 「코드로 복사」 줄들 (그 밖) — 이미 있던 같은 줄은 건너뜀 */
            char c[1024]; int cn = 0;
            if (simple) { char a[40]; edAlias("obJector", "oje", a, sizeof a); if (fabs(v[3]) + fabs(v[4]) + fabs(v[5]) > 1e-9) cn = snprintf(c, sizeof c, "%s.setRotation(\"%s\", [%g, %g, %g]);%s", a, SEL, v[3], v[4], v[5], nl); else c[0] = 0; cn += edCenter(c + cn, (int)sizeof c - cn, nl); }
            else cn = edCode(c, sizeof c, nl);
            int ind = 0; while (t[p + ind] == ' ' || t[p + ind] == '\t') ind++;
            int q = nx;   /* 아래에 이미 있는 같은 줄 (setModelPos · setRotation · … ("id" …)) 은 지움 */
            for (;;) { int qe = lineEnd(t, q), qn = qe; if (t[qn] == '\r' && t[qn + 1] == '\n') qn += 2; else if (t[qn]) qn++; if (qe == q) break;
                const char *f = strstr(t + q, idq); if (!(f && f < t + qe)) break; int hit = 0;
                for (int z = 0; z < 6; z++) { const char *g = strstr(t + q, NOSET[z]); if (g && g < f) hit = 1; } if (!hit) break; q = qn; }
            if (cn) {
                if (nx == e) { memcpy(o + on, nl, strlen(nl)); on += strlen(nl); }
                for (char *z = c; *z; ) { memcpy(o + on, t + p, (size_t)ind); on += (size_t)ind; char *ze = strstr(z, nl); size_t zl = ze ? (size_t)(ze - z) + strlen(nl) : strlen(z); memcpy(o + on, z, zl); on += zl; z += zl; }
                changed++; }
            if (q != nx) changed++;
            nx = q;
        }
        if (nx <= p) break; p = nx;
    }
    o[on] = 0;
    if (changed) { H->uSetText(o); char *t2 = H->uText(); if (t2) { int a = lineStart(t2, SELLINE); H->uSelect(a, lineEnd(t2, a)); H->free(t2); } H->uStatus(T("ED_PATCHED")); }
    free(o); H->free(t);
}
typedef int (*MlOpenFn)(const char *, const wchar_t *); typedef int (*MlOnlyFn)(int);
static void mlOpen(const char *id, int only) {   /* 고른 3D 오브젝트 · 묶음을 ModelList 플러그인으로 (그 플러그인의 modellist_open) */
    void *m = H->uPlugin ? H->uPlugin("modellist") : NULL; MlOpenFn fn = m && H->uSym ? (MlOpenFn)H->uSym(m, "modellist_open") : NULL; MlOnlyFn on = m && H->uSym ? (MlOnlyFn)H->uSym(m, "modellist_only") : NULL;
    if (!fn) { H->uStatus(T("ED_NOML")); return; }
    static char *buf; if (!buf && !(buf = malloc(32768))) return; char c[200]; snprintf(c, sizeof c, "model %s", id);
    if (!ctlCmd(c, buf, 32768)) { H->uStatus(T("NOT_RUNNING")); return; }
    if (!strncmp(buf, "err ", 4)) { H->uStatus(buf + 4); return; }
    wchar_t wid[128]; size_t i = 0; for (const unsigned char *q = (const unsigned char *)id; *q && i < 120; ) {   /* UTF-8 → wchar_t (Windows UTF-16 · 그 밖 UTF-32) */
        unsigned cp = *q++; int more = cp >= 0xF0 ? 3 : cp >= 0xE0 ? 2 : cp >= 0xC0 ? 1 : 0; cp &= more == 3 ? 7 : more == 2 ? 15 : more == 1 ? 31 : 127; while (more-- && *q) cp = cp << 6 | (*q++ & 63);
        if (sizeof(wchar_t) == 2 && cp > 0xFFFF) { cp -= 0x10000; wid[i++] = (wchar_t)(0xD800 + (cp >> 10)); wid[i++] = (wchar_t)(0xDC00 + (cp & 1023)); } else wid[i++] = (wchar_t)cp; }
    wid[i] = 0;
    if (!fn(buf, wid)) H->uStatus(T("ED_NOML")); else if (only && on) on(1);
}
static void edModelList(void) { if (!SEL[0]) { H->uStatus(T("ED_NOSEL")); return; } mlOpen(SEL, 0); }
static void edOff(void) { TBRON = 0; ASKF = 0; redraw(); }
static void edToggle(void) {
    if (!EXPON) return;
    if (!EDIT && !live()) { H->uStatus(T("NOT_RUNNING")); return; }
    EDIT = !EDIT; char r[64];
    if (EDIT) { CT->pause = 1; ctlCmd("edit on", r, sizeof r); EDSEQ = -1; edRefresh(1); }
    else { ctlCmd("edit off", r, sizeof r); ctlCmd("outline", r, sizeof r); ctlCmd("terbrush off", r, sizeof r); edOff(); }
    H->uStatus(EDIT ? T("ED_ON") : T("ED_OFF")); redraw();
}

/* ---- 시점 슬라이더 · 전체화면 · 카메라 ---- */
static int seekRunNow(void);
static int pendSeekTick(void) { if (!H->running()) { seekRunNow(); return 0; } if (++PENDSN > 150) { PENDSEEK = 0; H->uStatus(T("RUN_FAIL")); return 0; } return 1; }
static int retrySeekTick(void) { RETRYSEEK = 0; seekRunNow(); return 0; }
static int seekRunNow(void) {   /* 앞 실행이 끝난 뒤: 입력 = 처음부터 그 시각까지의 매크로 입력만 · 파일 = 처음 상태 (session/base) */
    char a[PN], b[PN]; size_t n = 0;
    rp(a, "session/timeline.txt"); char *t = readA(a, &n); size_t L = 0; char *o = malloc((t ? n : 0) + 1); if (!o) { free(t); return 0; }
    for (char *q = t; q && *q; ) { char *e = strchr(q, '\n'); size_t ln = e ? (size_t)(e - q + 1) : strlen(q); const char *sp = strchr(q, ' '); int mac = sp && (sp[1] == 'D' || sp[1] == 'U');
        if (mac && atof(q) <= SEEKMS + 0.05) { memcpy(o + L, q, ln); L += ln; } q += ln; }
    o[L] = 0; free(t);
    rp(b, "session/seek.txt"); writeA(b, o, L); rp(b, "session/rec.txt"); writeA(b, o, L); free(o);
    rp(a, "session/seekwork"); delTree(a); rp(b, "session/base"); if (exists(b)) copyTree(b, a); else mkdirs(a);
    SEEKGO = 1;
    if (!H->run()) { SEEKGO = 0; if (RETRYSN < 12) { RETRYSEEK = 1; RETRYSN++; tmSet(TM_RETRYSEEK, 250, retrySeekTick); return 0; } RETRYSN = 0; PENDSEEK = 0; H->uStatus(T("RUN_FAIL")); return 0; }
    RETRYSN = 0; PENDSEEK = 0;
    stf(T("TS_GOING"), SEEKMS / 1000.0); return 0;
}
static void seekTo(int ms) {   /* 처음부터 그 시각까지 다시 (실행기가 기다리지 않고 빨리 감음) 한 뒤 멈춤 */
    if (!EXPON || !projRoot()) return;
    if (!RUNNING && !PENDSEEK) { H->uStatus(T("NOT_RUNNING")); return; }
    if (live() && CT->replaying) { H->uStatus(T("PT_REPLAYING")); return; }
    if (PENDSEEK || RETRYSEEK) return;
    if (ms < 0) ms = 0; if (ms > TMAXMS) ms = TMAXMS;
    if (!TLON) { char a[PN], b[PN]; rp(a, "session/rec.txt"); rp(b, "session/timeline.txt"); copyFile(a, b); TLON = 1; }   /* 지금까지의 입력 전부 (뒤로 갔다가 다시 앞으로 갈 수 있게) */
    SEEKMS = ms;
    { char f[200]; snprintf(f, sizeof f, "[Emulator] %s", T("TS_LOG")); logf_(f, ms / 1000.0); }
    if (H->running()) { PENDSEEK = 1; PENDSN = 0; H->stop(); tmSet(TM_PENDSEEK, 40, pendSeekTick); return; }
    seekRunNow();
}
static void tsTick(void) {   /* 슬라이더 = 지금 게임 시각 · 끝 = 이 실행에서 간 가장 늦은 시각 */
    TSL.on = live() && !CT->replaying;
    if (!live()) return;
    int vt = (int)CT->vt;
    if (!CT->replaying) {
        if (TLON && !CT->pause && CT->frames > 2) { TLON = 0; TMAXMS = vt; int w = 0; for (int i = 0; i < NMT; i++) if (MTICK[i] <= vt) MTICK[w++] = MTICK[i]; NMT = w; }   /* 그 시각에서 다시 갔음 = 뒤 기록은 버림 */
        if (!TLON && vt > TMAXMS) TMAXMS = vt;
    }
    if (!TDRAG) { TSL.max = TMAXMS / 100; TSL.pos = vt / 100; if (TSL.pos > TSL.max) TSL.pos = TSL.max; }
    if (ASKF != W_TSEC && !TDRAG) snprintf(TSECT, sizeof TSECT, "%.1f", vt / 1000.0);
    snprintf(TTOT, sizeof TTOT, T("TS_TOTAL"), TMAXMS / 1000.0);
}
static void freeToggle(void) {   /* 카메라 벗어나기: 게임 카메라를 떠나 자유 시점 / 카메라 맞추기 = 게임 카메라로 */
    if (!live()) { H->uStatus(T("NOT_RUNNING")); return; }
    char r[128]; if (!ctlCmd(FREEC ? "cam off" : "cam free", r, sizeof r) || strncmp(r, "ok", 2)) { H->uStatus(T("ED_CAMFAIL")); return; }
    FREEC = !FREEC; H->uStatus(T(FREEC ? "ST_CAMFREE" : "ST_CAMFIT")); if (EDIT) edRefresh(1); redraw();
}
static void fullToggle(void) {   /* 전체화면 = 게임 화면만 모니터 가득 (Dev. 의 칸 · 머리 단추 모두 숨김) · F11 (게임 창에서도) · Esc (Dev. 쪽) 로 돌아옴 */
    static const int P[] = { JDH_PANE_TOOLBAR, JDH_PANE_STRIP, JDH_PANE_PROJECT, JDH_PANE_TABS, JDH_PANE_LOG, JDH_PANE_STATUS, JDH_PANE_RIGHT };
    if (!H->hide) return; FULL = !FULL;
    if (FULL) H->cvShow(TAB, 1);   /* Emulator 탭을 띄운 채 */
#ifdef _WIN32
    static WINDOWPLACEMENT wp0; static LONG_PTR st0; static int had;   /* 테두리 없는 창으로 그 모니터 가득 (끝내면 원래 모양 · 크기 · 자리) */
    if (FULL && H->main) { wp0.length = sizeof wp0; had = GetWindowPlacement(H->main, &wp0); st0 = GetWindowLongPtrW(H->main, GWL_STYLE);
        MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromWindow(H->main, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongPtrW(H->main, GWL_STYLE, (st0 & ~(LONG_PTR)(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU)) | WS_POPUP);
        SetWindowPos(H->main, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW); }
#endif
    for (int i = 0; i < (int)(sizeof P / sizeof *P); i++) H->hide(P[i], FULL);
#ifdef _WIN32
    if (!FULL && had && H->main) { SetWindowLongPtrW(H->main, GWL_STYLE, st0); SetWindowPos(H->main, NULL, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER); SetWindowPlacement(H->main, &wp0); had = 0; }
#endif
    H->uStatus(FULL ? T("FULL_ON") : T("FULL_OFF")); redraw();
}

/* ---- 오브젝트 도구 창 (왼쪽 줄 · 실행기 「list」 → 트리 · 누르면 그것과 하위를 빛냄 + ModelList 에 그것만)
 *   층 목록: 「오브젝트 층」 · 「캔버스 층」 (can.setUi · 3D 위 2D) 으로 나눔 · 층마다 「편집」 = 3D 장면의 오브젝트 층 → ModelList · 그 밖 → LayerCake
 *   왼쪽 아래 장면 메뉴 (can.setUpScene 뒤): 고른 장면을 그림으로만 봄 (sceneview) · 지금 켜진 장면이 아니면 「멈춤」 · 「소스에 적용」 = 편집기에서 바꾼 값을 만든 줄에 씀 */
typedef struct { char *id; char label[160]; int depth, hdr; } ORow;   /* hdr: 0 오브젝트 줄 · 1 오브젝트 층 머리 · 2 캔버스 층 머리 */
static ORow *ORW;   /* 4096 줄 · 오브젝트 창을 처음 채울 때 잡음 (DLL 을 불러오기만 해도 잡히던 720 KB) */ static int OSEL = -1, OSCR;
static int SCON, SCNOW, SCVIEW = -1, NSC; static char SCNM[64][64], SCKD[64][4], SCST[64][8];   /* 장면: 켜짐 · 지금 · 보는 장면 (-1 = 지금 것) · 이름 · 종류 · 상태 */
static int LAYED = -1, LAYL; static char *LAYIDS[1024]; static int NLAYID;   /* 마지막으로 연 층 편집기 (0 ModelList · 1 LayerCake) · 층 · 그 id 들 */
static void objClear(void) { for (int i = 0; i < NOID; i++) free(ORW[i].id); NOID = 0; OHASH = 0; OSEL = -1; OSCR = 0; NSC = 0; SCON = 0; SCVIEW = -1; if (OBJP) H->cvRedraw(OBJP); }
static int scView(void) { return SCVIEW >= 0 ? SCVIEW : SCNOW; }
static int inSc(const char *csv) {   /* 장면 칸 (쉼표 · -1 = 모두 · 빈 칸 = 모두) 에 보는 장면이 있는지 */
    if (!SCON || !csv[0]) return 1; int sc = scView();
    for (const char *q = csv; *q; ) { int v = atoi(q); if (v == -1 || v == sc) return 1; q = strchr(q, ','); if (!q) break; q++; }
    return 0;
}
static void objAdd(char **ln, int n, const char *par, int depth, int ui) {
    for (int i = 0; i < n && NOID < 4096; i++) {
        char *f[24]; int m = 0; char tmp[700]; snprintf(tmp, sizeof tmp, "%s", ln[i]); for (char *q = tmp; q && m < 24; ) { f[m++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
        if (m < 14 || strcmp(f[13], par)) continue;
        if (m >= 21 && (atoi(f[18]) != ui || !inSc(f[20]))) continue;
        if (m < 21 && ui) continue;
        ORow *r = &ORW[NOID++]; r->id = strdup(f[0]); r->depth = depth; r->hdr = 0;
        snprintf(r->label, sizeof r->label, "%s   %s", f[0], !strcmp(f[1], "group") ? T("OBJ_GROUP") : !strcmp(f[1], "3d") ? "3D" : m >= 22 && !strcmp(f[21], "text") ? T("OBJ_TEXT") : "2D");
        if (!strcmp(f[1], "group") && depth < 16) objAdd(ln, n, f[0], depth + 1, ui);
    }
}
static void scRefresh(void) {
    static char buf[8192]; NSC = 0; SCON = 0; if (!ctlCmd("scenes", buf, sizeof buf) || strncmp(buf, "ok", 2)) return;
    char *f[6]; int m = 0; char *e = strchr(buf, '\n'); if (e) *e = 0; for (char *q = buf; q && m < 6; ) { f[m++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
    if (m < 4) return; SCON = atoi(f[1]); SCNOW = atoi(f[2]); SCVIEW = atoi(f[3]);
    for (char *q = e ? e + 1 : NULL; q && *q && NSC < 64; ) {
        char *ne = strchr(q, '\n'); if (ne) *ne = 0; char *g[5]; int k = 0; for (char *z = q; z && k < 5; ) { g[k++] = z; z = strchr(z, '\t'); if (z) *z++ = 0; }
        if (k >= 4) { int i = atoi(g[0]); if (i >= 0 && i < 64) { snprintf(SCNM[i], 64, "%s", g[1][0] ? g[1] : T("SC_FIRST")); snprintf(SCKD[i], 4, "%s", g[2]); snprintf(SCST[i], 8, "%s", g[3]); if (i + 1 > NSC) NSC = i + 1; } }
        q = ne ? ne + 1 : NULL;
    }
}
static void objRefresh(int force) {
    if (!OBJP || !live() || CT->replaying) return;
    static char *buf; if (!buf && !(buf = malloc(32768))) return; if (!ctlCmd("list", buf, 32768) || strncmp(buf, "ok", 2)) return;
    int osc = SCON, onow = SCNOW, oview = SCVIEW, onsc = NSC; scRefresh();
    unsigned hs = 2166136261u;   /* 이름 · 종류 · 든 묶음 · 층 · 장면만 셈 (위치가 바뀌어도 트리를 다시 만들지 않음) */
    for (char *q = buf; *q; ) {
        char *e = strchr(q, '\n'), *end = e ? e : q + strlen(q); int col = 0;
        for (char *z = q; z < end; z++) { if (*z == '\t') col++; if (col < 2 || col == 13 || col == 18 || col == 20) hs = (hs ^ (unsigned char)*z) * 16777619u; }
        hs = (hs ^ 10u) * 16777619u; q = e ? e + 1 : end;
    }
    hs = (hs ^ (unsigned)(SCON * 7 + SCNOW * 131 + (SCVIEW + 1) * 9973 + NSC * 31)) * 16777619u;
    if (!force && hs == OHASH && osc == SCON && onow == SCNOW && oview == SCVIEW && onsc == NSC) return;
    if (!ORW && !(ORW = calloc(4096, sizeof *ORW))) return;
    char keep[128] = ""; if (OSEL >= 0 && OSEL < NOID && ORW[OSEL].id) snprintf(keep, sizeof keep, "%s", ORW[OSEL].id);
    for (int i = 0; i < NOID; i++) free(ORW[i].id); NOID = 0; OSEL = -1; OHASH = hs;
    static char **ln; if (!ln && !(ln = malloc(4096 * sizeof *ln))) return; int n = 0; for (char *q = strchr(buf, '\n'); q && n < 4096; ) { q++; ln[n++] = q; q = strchr(q, '\n'); if (q) *q = 0; }
    for (int ui = 0; ui < 2; ui++) {
        ORow *h = &ORW[NOID++]; h->id = NULL; h->depth = 0; h->hdr = ui + 1; snprintf(h->label, sizeof h->label, "%s", T(ui ? "LAY_UI" : "LAY_OBJ"));
        objAdd(ln, n, "", 1, ui);
    }
    if (keep[0]) for (int i = 0; i < NOID; i++) if (ORW[i].id && !strcmp(ORW[i].id, keep)) OSEL = i;
    H->cvRedraw(OBJP);
}
static void objPick(const char *id) {   /* 그것과 하위를 빛냄 · ModelList 에 그것만 (3D 만) */
    char c[200], r[64]; snprintf(c, sizeof c, "glow %s", id); ctlCmd(c, r, sizeof r);
    snprintf(c, sizeof c, "info %s", id); char a[1024]; ctlCmd(c, a, sizeof a);
    if (strstr(a, "\t3d\t") || strstr(a, "\tgroup\t")) mlOpen(id, 1);
    stf(T("OBJ_GLOW"), id);
}
/* 층 편집: 3D 장면의 오브젝트 층 → ModelList (layermodel) · 그 밖 (2D 장면 · 캔버스 층) → LayerCake (layercode → DisPlayer 코드) */
typedef int (*MlCodeInFn)(const char *); typedef int (*MlShowFn)(int); typedef double (*MlValFn)(const char *, int);
static int layIs3D(void) {
    int sc = scView(); if (SCON && sc >= 0 && sc < NSC && SCKD[sc][0] != '-') return !strcmp(SCKD[sc], "3d");
    char r[64]; snprintf(r, sizeof r, "layermodel %d", SCON ? sc : -1); static char b[1024]; return ctlCmd(r, b, sizeof b) && strstr(b, "\nnode\t") != NULL;   /* 장면 기능 없음: 3D 오브젝트가 있으면 3D */
}
static void layEdit(int ui) {
    if (!live()) { H->uStatus(T("NOT_RUNNING")); return; }
    int sc = SCON ? scView() : -1, three = !ui && layIs3D(); static char *buf; if (!buf && !(buf = malloc(65536))) return; char c[80];
    for (int i = 0; i < NLAYID; i++) free(LAYIDS[i]); NLAYID = 0;
    for (int i = 0; i < NOID && NLAYID < 1024; i++) if (ORW[i].id) { int u = 0; for (int k = i; k >= 0; k--) if (ORW[k].hdr) { u = ORW[k].hdr == 2; break; } if (u == ui) LAYIDS[NLAYID++] = strdup(ORW[i].id); }
    if (three) {
        snprintf(c, sizeof c, "layermodel %d", sc); if (!ctlCmd(c, buf, 65536)) { H->uStatus(T("NOT_RUNNING")); return; }
        void *m = H->uPlugin ? H->uPlugin("modellist") : NULL; MlOpenFn fn = m && H->uSym ? (MlOpenFn)H->uSym(m, "modellist_open") : NULL; MlOnlyFn on = m && H->uSym ? (MlOnlyFn)H->uSym(m, "modellist_only") : NULL;
        if (!fn) { H->uStatus(T("ED_NOML")); return; }
        if (on) on(0); fn(buf, L"Emulator"); LAYED = 0; LAYL = ui;
    } else {
        snprintf(c, sizeof c, "layercode %s %d", ui ? "ui" : "obj", sc); if (!ctlCmd(c, buf, 65536) || strncmp(buf, "ok", 2)) { H->uStatus(T("NOT_RUNNING")); return; }
        void *m = H->uPlugin ? H->uPlugin("layercake") : NULL; MlCodeInFn fn = m && H->uSym ? (MlCodeInFn)H->uSym(m, "modellist_code_in") : NULL; MlShowFn sh = m && H->uSym ? (MlShowFn)H->uSym(m, "modellist_show") : NULL;
        if (!fn) { H->uStatus(T("LAY_NOLC")); return; }
        fn(buf + 3); if (sh) sh(1); LAYED = 1; LAYL = ui;
    }
    stf(T("LAY_OPENED"), T(ui ? "LAY_UI" : "LAY_OBJ"), three ? "ModelList" : "LayerCake", NLAYID); redraw(); if (OBJP) H->cvRedraw(OBJP);
}
static int SELTXT;
static int selLoad(const char *id) {   /* info → 고른 것 (SEL · 종류 · 파일 · 줄 · 값) — 「소스에 적용」 이 edPatch 를 부르기 전 */
    char q[200], a[1200]; snprintf(q, sizeof q, "info %s", id); if (!ctlCmd(q, a, sizeof a) || strncmp(a, "ok", 2)) return 0;
    char *ln = strchr(a, '\n'); char *g[24]; int m = 0; for (char *z = ln ? ln + 1 : a; z && m < 24; ) { g[m++] = z; z = strchr(z, '\t'); if (z) *z++ = 0; }
    if (m < 14) return 0; SELTXT = m >= 22 && !strcmp(g[21], "text");
    snprintf(SEL, sizeof SEL, "%s", id); snprintf(SELKIND, sizeof SELKIND, "%s", g[1]); snprintf(SELFILE, sizeof SELFILE, "%s", g[11]); SELLINE = atoi(g[12]); SELHB = m >= 18 && atoi(g[14]);
    double v[12] = {atof(g[2]), atof(g[3]), atof(g[4]), atof(g[8]), atof(g[9]), atof(g[10]), atof(g[5]), atof(g[6]), atof(g[7]), SELHB ? atof(g[15]) : 0, SELHB ? atof(g[16]) : 0, SELHB ? atof(g[17]) : 0}; memcpy(SV, v, sizeof v);
    return 1;
}
static void layApply(void) {   /* 편집기에서 바꾼 위치 · 돌림 · 크기 → 실행 중인 게임 + 만든 줄 (바뀐 것만) */
    if (LAYED < 0 || !live()) { H->uStatus(T("LAY_NOED")); return; }
    void *m = H->uPlugin ? H->uPlugin(LAYED ? "layercake" : "modellist") : NULL; MlValFn val = m && H->uSym ? (MlValFn)H->uSym(m, "modellist_val") : NULL;
    if (!val) { H->uStatus(T(LAYED ? "LAY_NOLC" : "ED_NOML")); return; }
    int done = 0, nofile = 0; char keepSel[128]; snprintf(keepSel, sizeof keepSel, "%s", SEL);
    for (int i = 0; i < NLAYID; i++) {
        if (!selLoad(LAYIDS[i])) continue;
        double nv[9]; int ok = 1; for (int k = 0; k < 9; k++) { nv[k] = val(LAYIDS[i], k); if (nv[k] < -1e299) ok = 0; } if (!ok) continue;
        int two = !strcmp(SELKIND, "2d"); if (two) { nv[2] = SV[2]; nv[3] = nv[4] = 0; nv[8] = SV[8]; if (SELTXT) { nv[6] = SV[6]; nv[7] = SV[7]; } }   /* 글자는 크기를 LayerCake 상자로 바꾸지 않음 (위치 · 돌림만) */
        double d = 0; for (int k = 0; k < 9; k++) d += fabs(nv[k] - SV[k]); if (d < 1e-7) continue;
        static const char *W[3] = {"pos", "rot", "scale"}; char c[300], r[300];
        for (int g = 0; g < 3; g++) { if (g == 2 && !strcmp(SELKIND, "group")) continue; snprintf(c, sizeof c, "set %s %s %.9g %.9g %.9g", SEL, W[g], nv[g * 3], nv[g * 3 + 1], nv[g * 3 + 2]); ctlCmd(c, r, sizeof r); }
        memcpy(SV, nv, sizeof nv); char p[PN]; if (!edAbs(p)) { nofile++; continue; }
        edPatch(); done++;
    }
    if (keepSel[0]) snprintf(SEL, sizeof SEL, "%s", keepSel); else SEL[0] = 0; edRefresh(1);
    char msg[300]; snprintf(msg, sizeof msg, T("LAY_APPLIED"), done, nofile); H->uStatus(msg); logf_("[Emulator] %s", msg);
}
static void scPick(int i, void *ud) {
    (void)ud; if (i < 0 || i >= NSC) return; char c[60], r[60];
    snprintf(c, sizeof c, i == SCNOW ? "sceneview off" : "sceneview %d", i); ctlCmd(c, r, sizeof r); SCVIEW = i == SCNOW ? -1 : i;
    objRefresh(1); if (SCVIEW >= 0) stf(T("SC_FROZEN"), SCNM[i]); else stf(T("SC_NOW"), SCNM[i]);
}
static void scMenu(void) {
    if (!SCON || !NSC) { H->uStatus(T("SC_NONE")); return; } char m[4096]; int L = 0;
    for (int i = 0; i < NSC && L < 3900; i++) L += snprintf(m + L, sizeof m - L, "%s%s%s%s", i ? "\n" : "", i == scView() ? "✓ " : "", SCNM[i], !strcmp(SCST[i], "now") ? T("SC_TAG_NOW") : !strcmp(SCST[i], "popup") ? T("SC_TAG_POP") : "");
    H->uMenu(m, scPick, NULL);
}
static void drawObj(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud; HitTab *t = &HOBJ; t->n = 0; int lh = H->cvLineH(cv, JDH_F_UI);
    if (!RUNNING) { wrapText(cv, S(10), S(10), w - S(20), h, T("OBJ_IDLE"), C(JDH_C_DIM), JDH_F_UI); return; }
    btn(cv, t, S(6), S(4), w - S(12) > S(40) ? w - S(12) : S(40), S(24), 1, T("OBJ_CLEAR"), 1, 0);
    int foot = S(64), y0 = S(34), rh = lh + S(6), vis = (h - y0 - foot) / (rh > 0 ? rh : 1);
    if (OSCR > NOID - vis) OSCR = NOID - vis; if (OSCR < 0) OSCR = 0;
    for (int i = OSCR, y = y0; i < NOID && y + rh <= h - foot; i++, y += rh) {
        if (ORW[i].hdr) {
            H->cvFill(cv, 0, y, w, rh, C(JDH_C_PANEL2)); textIn(cv, S(8), y, w - S(80), rh, ORW[i].label, C(JDH_C_ACCENT), JDH_F_UI, 0);
            btn(cv, t, w - S(66), y + S(2), S(60), rh - S(4), 50 + ORW[i].hdr - 1, T("LAY_EDIT"), 1, LAYED >= 0 && LAYL == ORW[i].hdr - 1); continue;
        }
        if (i == OSEL) H->cvFill(cv, 0, y, w, rh, C(JDH_C_ACCENT2)); else if (t->hov == 100 + i) H->cvFill(cv, 0, y, w, rh, C(JDH_C_PANEL2));
        int x = S(10) + ORW[i].depth * S(16); if (ORW[i].depth > 1) H->cvLine(cv, x - S(10), y + rh / 2, x - S(3), y + rh / 2, C(JDH_C_DIM));
        textIn(cv, x, y, w - x - S(4), rh, ORW[i].label, C(JDH_C_TEXT), JDH_F_UI, 0); hitAdd(t, 0, y, w, rh, 100 + i);
    }
    int fy = h - foot + S(4), bw = (w - S(16)) / 2;   /* 아래: 장면 (왼쪽) · 소스에 적용 (오른쪽) · 멈춤 표시 */
    if (SCON && NSC) { char b[120]; int sc = scView(); snprintf(b, sizeof b, "%s %s ▾", T("SC_LABEL"), sc >= 0 && sc < NSC ? SCNM[sc] : "?"); btn(cv, t, S(6), fy, bw, S(26), 2, b, 1, SCVIEW >= 0); }
    btn(cv, t, S(10) + bw, fy, bw, S(26), 3, T("LAY_APPLY"), LAYED >= 0, 0);
    if (SCON && SCVIEW >= 0 && SCVIEW != SCNOW) { H->cvFill(cv, S(6), fy + S(30), w - S(12), S(24), (JdhColor)0x00AA5A28u); textIn(cv, S(12), fy + S(30), w - S(24), S(24), T("SC_FROZEN_TAG"), (JdhColor)0x00FFFFFFu, JDH_F_UI, 0); }
}
static int inObj(const JdhInput *in, void *ud) {
    (void)ud; HitTab *t = &HOBJ;
    if (in->kind == JDH_IN_MOVE) { int k = hitAt(t, in->x, in->y); if (k != t->hov) { t->hov = k; return 1; } return 0; }
    if (in->kind == JDH_IN_LEAVE) { t->hov = 0; return 1; }
    if (in->kind == JDH_IN_WHEEL) { OSCR -= in->wheel * 3; if (OSCR < 0) OSCR = 0; return 1; }
    if (in->kind != JDH_IN_DOWN || in->button != 1) return 0;
    int k = hitAt(t, in->x, in->y);
    if (k == 1) { char r[64]; ctlCmd("glow", r, sizeof r); OSEL = -1; H->uStatus(T("OBJ_GLOWOFF")); return 1; }
    if (k == 2) { scMenu(); return 1; }
    if (k == 3) { layApply(); return 1; }
    if (k == 50 || k == 51) { layEdit(k - 50); return 1; }
    if (k >= 100 && k - 100 < NOID && ORW[k - 100].id) { OSEL = k - 100; objPick(ORW[OSEL].id); return 1; }
    return 0;
}
static void mlPoll(void) {   /* 오버레이의 ModelList 단추 (실행기의 요청 횟수가 늘면) */
    char r[512]; if (!ctlCmd("state", r, sizeof r)) return;
    char *f[12]; int n = 0; for (char *q = r; q && n < 12; ) { f[n++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
    if (n < 8) return; int k = atoi(f[7]);
    if (MLSEEN < 0) { MLSEEN = k; return; }
    if (k != MLSEEN) { MLSEEN = k; if (f[3][0]) mlOpen(f[3], 1); }
}

/* ---- 탭 그리기 · 입력 ---- */
static int HDRH(void) { return FULL ? 0 : S(EXPON ? 86 : 52); }
static const char *BTK[NBTN] = { "BTN_RESHOOT", "BTN_PTSAVE", "BTN_PTLOAD", "BTN_MACRO", "PAUSE", "BTN_SPEED1", "BTN_EDIT", "BTN_FULL", "BTN_CAMFREE" };
static const char *btLabel(int i, char *buf, int n) {
    switch (i) {
    case 4: return live() && CT->pause ? T("RESUME") : T("PAUSE");
    case 5: spdLabel(buf, n); return buf;
    case 6: return EDIT ? T("ED_DONE") : T("BTN_EDIT");
    case 7: return FULL ? T("BTN_UNFULL") : T("BTN_FULL");
    case 8: return FREEC ? T("BTN_CAMFIT") : T("BTN_CAMFREE");
    default: return T(BTK[i]);
    }
}
static char LBL[200][64];   /* 단추 id → 보이는 글 (emulator_ui "click …" 가 글로 찾음) */
static void tbtn(JdhCanvas *cv, int x, int y, int w, int h, int id, const char *label, int enabled, int on) { if (id > 0 && id < 200) snprintf(LBL[id], sizeof LBL[id], "%s", label); btn(cv, &HTAB, x, y, w, h, id, label, enabled, on); }
static void btnTab(JdhCanvas *cv, int x, int y, int w, int h, int id, const char *label, int enabled, int on) { if (BT_Y0 >= 0 && (y < BT_Y0 || y + h > BT_Y1)) return; tbtn(cv, x, y, w, h, id, label, enabled, on); }
static int WANTSHOT;   /* 1 = 아직 찍은 적 없음 · 2 = 저장돼서 옛 그림 ·  시작 · 프로젝트 열 때: 탭을 실제로 볼 때 처음 찍음 (보지 않으면 게임을 띄우지도 · 그림을 들고 있지도 않음) */
static int reshotTick(void) { if (!RUNNING && !H->running()) capture(); return 0; }
static void drawEdit(JdhCanvas *cv, int w, int h) {   /* 오른쪽 칸 (편집 중일 때만) */
    HitTab *t = &HTAB; int x = w - S(PW) - S(8), y = HDRH(), cw = S(PW) - S(4); (void)h;
    H->cvFill(cv, x - S(4), y - S(4), cw + S(12), h - y, C(JDH_C_BG));
    { int sh = LH * 3 + S(4); if (sh < S(58)) sh = S(58); wrapText(cv, x, y, cw, y + sh, SELLAB, C(JDH_C_ACCENT), JDH_F_UI); y += sh; }
    check(cv, t, x, y, cw, S(22), W_PCD, T("ED_PCD"), PCDON); y += S(26);
    static const char *K[4] = { "ED_T_MOVE", "ED_T_ROT", "ED_T_SCALE", "ED_T_PIVOT" };
    for (int k = 0; k < 4; k++) { char b[80]; snprintf(b, sizeof b, k == TOOLCUR ? "● %s" : "%s", T(K[k])); tbtn(cv, x + k * (cw / 4), y, cw / 4 - S(4), S(26), W_TOOL + k, b, 1, k == TOOLCUR); } y += S(32);
    static const char *RL[4] = { "ED_POS", "ED_ROT", "ED_SCALE", "ED_PIVOT" }; int pc = PCDON && !strcmp(SELKIND, "2d");
    for (int r = 0; r < 4; r++) { textIn(cv, x, y, S(46), S(24), T(r == 0 && pc ? "ED_PCDPOS" : RL[r]), C(JDH_C_TEXT), JDH_F_UI, 0);
        for (int k = 0; k < 3; k++) { int fw = (cw - S(48)) / 3; field(cv, t, x + S(48) + k * fw, y, fw - S(4), S(24), W_EE + r * 3 + k, EE[r * 3 + k], SEL[0] && !(r == 3 && EEDIS[k])); } y += S(28); }
    tbtn(cv, x + cw - S(90), y, S(86), S(26), W_APPLY, T("ED_APPLY"), SEL[0] != 0, 0); y += S(32);
    tbtn(cv, x, y, cw / 2 - S(4), S(26), W_GOTO, T("ED_GOTO"), SEL[0] != 0, 0); tbtn(cv, x + cw / 2, y, cw / 2 - S(4), S(26), W_COPY, T("ED_COPY"), SEL[0] != 0, 0);
    tbtn(cv, x, y + S(30), cw / 2 - S(4), S(26), W_PATCH, T("ED_PATCH"), SEL[0] != 0, 0); tbtn(cv, x + cw / 2, y + S(30), cw / 2 - S(4), S(26), W_ML, "ModelList", SEL[0] != 0, 0); y += S(68);
    check(cv, t, x, y, cw - S(100), S(24), W_CAM, T("ED_CAM"), CAMON); tbtn(cv, x + cw - S(96), y, S(92), S(24), W_CAMOFF, T("ED_CAMOFF"), 1, 0); y += S(30);
    static const char *CL[5] = { "ED_YAW", "ED_PITCH", "ED_DIST", "ED_FOV", "ED_AT" };
    for (int k = 0; k < 4; k++) { textIn(cv, x, y, S(60), S(26), T(CL[k]), C(JDH_C_TEXT), JDH_F_UI, 0); slider(cv, t, x + S(60), y, cw - S(64), S(26), W_ETB + k, &ETB[k], NULL, 0); y += S(30); }
    textIn(cv, x, y, S(60), S(24), T(CL[4]), C(JDH_C_TEXT), JDH_F_UI, 0); for (int k = 0; k < 3; k++) { int fw = (cw - S(60)) / 3; field(cv, t, x + S(60) + k * fw, y, fw - S(4), S(24), W_ET + k, ETX[k], 1); } y += S(36);
    static const char *TM[7] = { "ED_TBR_RAISE", "ED_TBR_LOWER", "ED_TBR_FLAT", "ED_TBR_SMOOTH", "ED_TBR_PAINT", "ED_TBR_CCUT", "ED_TBR_CFILL" };
    check(cv, t, x, y, cw / 2 - S(4), S(24), W_TBR, T("ED_TBR"), TBRON);
    { char b[120]; snprintf(b, sizeof b, "%s  ▾", T(TM[TBRM >= 0 && TBRM < 7 ? TBRM : 0])); field(cv, t, x + cw / 2, y, cw / 2 - S(4), S(24), W_TBRM, b, 1); } y += S(30);
    static const char *TL[3] = { "ED_TBR_R", "ED_TBR_S", "ED_TBR_L" };
    for (int k = 0; k < 3; k++) { int cx = x + k * (cw / 3); textIn(cv, cx, y, S(44), S(24), T(TL[k]), C(JDH_C_TEXT), JDH_F_UI, 0); field(cv, t, cx + S(44), y, cw / 3 - S(48), S(24), W_TBRE + k, TBRE[k], 1); } y += S(30);
    tbtn(cv, x + cw / 2, y, cw / 2 - S(4), S(26), W_TBRSAVE, T("ED_TBRSAVE"), 1, 0);
}
static void drawTab(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud; HitTab *t = &HTAB; t->n = 0; LH = H->cvLineH(cv, JDH_F_UI);
    int lw = LASTW, lh = LASTH; LASTW = w; LASTH = h;
    if (WANTSHOT && !BUSY) { int old = WANTSHOT == 2; WANTSHOT = 0; if ((!SHOT || old) && !RUNNING) { if (old) tmSet(TM_RESHOT, 300, reshotTick); else capture(); } }
    H->cvFill(cv, 0, 0, w, h, C(JDH_C_BG));
    if (FULL) {   /* 전체화면: 게임 화면만 (머리 · 여백 없음) */
        H->cvFill(cv, 0, 0, w, h, 0);
        if (RUNNING) { int nw, nh; resFit(w, h, &nw, &nh); int nx = (w - nw) / 2, ny = (h - nh) / 2;
            natPlace(NATSHOWN, nx, ny, nw, nh); if (!NATSHOWN) wrapText(cv, S(24), S(24), w - S(48), h, T("RUN_HINT"), C(JDH_C_DIM), JDH_F_UI); }
        else { natPlace(0, 0, 0, 0, 0);
            if (SHOT) { double k = (double)w / SW; if ((double)h / SH < k) k = (double)h / SH; int dw = (int)(SW * k), dh = (int)(SH * k); H->cvImage(cv, (w - dw) / 2, (h - dh) / 2, dw, dh, SHOT, SW, SH); }
            wrapText(cv, S(24), S(24), w - S(48), S(80), T("FULL_HINT"), C(JDH_C_DIM), JDH_F_UI); }
        return;
    }
    /* 머리 단추 (오른쪽부터: 다시 찍기 · 지점 불러오기 · 지점 저장 · 매크로 생성 · 일시 정지 · 배속 · 전체화면 · 편집) */
    static const int ord[8] = { 0, 2, 1, 3, 4, 5, 7, 6 }; int bw[NBTN], need = 0; char sb[NBTN][64]; const char *lab[NBTN];
    for (int i = 0; i < NBTN; i++) { lab[i] = btLabel(i, sb[i], sizeof sb[i]); bw[i] = S(i == 2 ? 108 : 92); int tw = H->cvTextW(cv, lab[i], JDH_F_UI) + S(20); if (tw > bw[i]) bw[i] = tw; }
    for (int j = 0; j < 8; j++) { int k = ord[j]; if (k == 6 && !EXPON) continue; need += bw[k] + S(6); }
    double sc = 1; int room = w - S(12) - S(140); if (need > room && need > 0) { sc = (double)room / need; if (sc < 0.7) sc = 0.7; }   /* 좁으면 단추를 줄여 머리 글이 잘리지 않게 */
    int x = w - S(12);
    for (int j = 0; j < 8; j++) { int k = ord[j]; if (k == 6 && !EXPON) continue; int b = (int)(bw[k] * sc); x -= b; tbtn(cv, x, S(10), b, S(30), W_BT + k, lab[k], k == 0 ? !BUSY : 1, (k == 3 && MACON) || (k == 4 && live() && CT->pause) || (k == 6 && EDIT) || (k == 7 && FULL)); x -= S(6); }
    int btnl = x;
    textIn(cv, S(12), S(10), S(116), S(30), T("TAB"), C(JDH_C_TEXT), JDH_F_BOLD, 0);
    if (btnl - S(8) > S(130)) textIn(cv, S(130), S(10), btnl - S(8) - S(130), S(30), WHEN, RUNNING ? C(JDH_C_ACCENT) : C(JDH_C_DIM), JDH_F_UI, 0);
    if (EXPON) {   /* 둘째 줄: 시점 슬라이더 · 초 칸 · 끝 시각 · 카메라 벗어나기 (전체화면은 0.10.2 부터 첫 줄) */
        int y = S(50), cfw = (int)fmax(S(120), H->cvTextW(cv, lab[8], JDH_F_UI) + S(20));
        tbtn(cv, w - S(12) - cfw, y, cfw, S(28), W_BT + 8, lab[8], 1, FREEC);
        int right = w - S(12) - cfw - S(8);
        textIn(cv, S(12), y, S(58), S(28), T("TS_LABEL"), C(JDH_C_DIM), JDH_F_UI, 0);
        int tw = right - S(72) - S(6) - S(76) - S(6) - S(110); if (tw < S(60)) tw = S(60);
        { double tk[64]; for (int i = 0; i < NMT; i++) tk[i] = MTICK[i] / 100; slider(cv, t, S(72), y, tw, S(28), W_TSL, &TSL, tk, NMT); }
        field(cv, t, S(72) + tw + S(6), y + S(2), S(76), S(24), W_TSEC, TSECT, TSL.on);
        textIn(cv, S(72) + tw + S(6) + S(80), y, S(110), S(28), TTOT, C(JDH_C_DIM), JDH_F_UI, 0);
    }
    int mw = MACON ? S(MWV) : 0, hy = HDRH(), ax = S(12) + (mw ? mw + S(12) : 0), aw = w - S(24) - (EDIT ? S(PW) + S(8) : 0) - (mw ? mw + S(12) : 0), ah = h - hy - S(12); if (aw < 10) aw = 10; if (ah < 10) ah = 10;
    if (mw) {   /* 매크로 칸 | 실행 · 코드 칸 경계 (끌어서 너비 바꿈) */
        int gx = S(12) + mw, on = HTAB.hov == W_MSPL || HTAB.down == W_MSPL;
        H->cvFill(cv, gx + S(5), hy, S(2), ah, on ? C(JDH_C_ACCENT) : C(JDH_C_DIM));
        for (int k = -1; k <= 1; k++) H->cvFill(cv, gx + S(4), hy + ah / 2 + k * S(6) - S(1), S(4), S(2), on ? C(JDH_C_ACCENT) : C(JDH_C_DIM));
        hitAdd(&HTAB, gx, hy, S(12), ah, W_MSPL);
    }
    if (RUNNING) {
        int nw, nh; resFit(aw, ah, &nw, &nh); int nx = ax + (aw - nw) / 2, ny = hy + (ah - nh) / 2;   /* 정한 비율 · 해상도 (가운데 · 남는 곳은 여백) */
        natPlace(NATSHOWN, nx, ny, nw, nh);
        if (!NATSHOWN) wrapText(cv, ax, hy, aw, hy + ah, T("RUN_HINT"), C(JDH_C_DIM), JDH_F_UI);
    } else {
        natPlace(0, 0, 0, 0, 0);
        if (SHOT && !MSGT[0]) {
            double k = (double)aw / SW; if ((double)ah / SH < k) k = (double)ah / SH; if (RESW > 0 && RESH > 0 && k > 1) k = 1;
            int dw = (int)(SW * k), dh = (int)(SH * k), dx = ax + (aw - dw) / 2, dy = hy + (ah - dh) / 2;
            H->cvImage(cv, dx, dy, dw, dh, SHOT, SW, SH); H->cvFrame(cv, dx - 1, dy - 1, dw + 2, dh + 2, C(JDH_C_LINE));
        } else wrapText(cv, ax, hy, aw, hy + ah, MSGT[0] ? MSGT : T("PRESS_RESHOOT"), strstr(MSGT, "\xE2\x9C\x96") ? C(JDH_C_ERROR) : C(JDH_C_DIM), JDH_F_UI);
        if (SHOT && !BUSY && !(RESW > 0 && RESH > 0) && (w != lw || h != lh)) { int ww = w - S(24), hh = h - hy - S(12); resFit(ww, hh, &ww, &hh); if (ww >= 160 && hh >= 120 && (abs(ww - SW) > 40 || abs(hh - SH) > 40)) tmSet(TM_RESHOT, 700, reshotTick); }   /* 탭 크기가 바뀌면 그 크기로 다시 찍음 */
    }
    if (mw) drawMacSide(cv, S(12), hy, mw, ah);
    if (EDIT) drawEdit(cv, w, h);
}
static char *fieldBuf(int id, int *cap) {
    if (id >= W_EE && id < W_EE + 12) { *cap = 40; return EE[id - W_EE]; }
    if (id >= W_ET && id < W_ET + 3) { *cap = 40; return ETX[id - W_ET]; }
    if (id >= W_TBRE && id < W_TBRE + 3) { *cap = 16; return TBRE[id - W_TBRE]; }
    if (id == W_TSEC) { *cap = 32; return TSECT; }
    return NULL;
}
static void askDone(const char *txt, void *ud) {
    int id = (int)(intptr_t)ud; ASKF = 0; if (!txt) { redraw(); return; }
    int cap = 0; char *b = fieldBuf(id, &cap); if (b) snprintf(b, (size_t)cap, "%s", txt);
    if (id >= W_EE && id < W_EE + 12) edApply();
    else if (id >= W_ET && id < W_ET + 3) edCamSend();
    else if (id >= W_TBRE && id < W_TBRE + 3) tbrSend();
    else if (id == W_TSEC) { char *e; double v = strtod(txt, &e); if (e != txt) seekTo((int)(v * 1000 + 0.5)); else H->uStatus(T("ED_BADNUM")); }
    redraw();
}
static void askField(int id) {
    char title[160] = ""; static const char *AX[3] = { "X", "Y", "Z" };
    if (id >= W_EE && id < W_EE + 12) { static const char *RL[4] = { "ED_POS", "ED_ROT", "ED_SCALE", "ED_PIVOT" }; int r = (id - W_EE) / 3; snprintf(title, sizeof title, "%s %s · %s", T(r == 0 && PCDON && !strcmp(SELKIND, "2d") ? "ED_PCDPOS" : RL[r]), AX[(id - W_EE) % 3], SEL); }
    else if (id >= W_ET && id < W_ET + 3) snprintf(title, sizeof title, "%s %s", T("ED_AT"), AX[id - W_ET]);
    else if (id >= W_TBRE && id < W_TBRE + 3) { static const char *TL[3] = { "ED_TBR_R", "ED_TBR_S", "ED_TBR_L" }; snprintf(title, sizeof title, "%s · %s", T("ED_TBR"), T(TL[id - W_TBRE])); }
    else if (id == W_TSEC) snprintf(title, sizeof title, "%s (s)", T("TS_LABEL"));
    int cap = 0; char *b = fieldBuf(id, &cap); if (!b) return;
    ASKF = id; H->uAsk(title, b, askDone, (void *)(intptr_t)id);
}
static void tbrmPick(int i, void *ud) { (void)ud; if (i >= 0 && i < 7) { TBRM = i; tbrSend(); redraw(); } }
static void tabAct(int k) {   /* 누른 것 (마우스 · emulator_ui "click …") */
    char r[64];
    if (macAct(k)) { redraw(); return; }
    if (k >= W_BT && k < W_BT + NBTN) { switch (k - W_BT) {
        case 0: capture(); break;
        case 1: if (projRoot()) savePoint(); break;
        case 2: pointMenu(); break;
        case 3: if (!projRoot()) H->uStatus(T("OPEN_PROJECT")); else { MACON = !MACON; MPS = 0; if (MACON) macShow(MSEL); } break;
        case 4: togglePause(); break;
        case 5: speedMenu(); break;
        case 6: edToggle(); break;
        case 7: fullToggle(); break;
        case 8: freeToggle(); break; } }
    else if (k >= W_TOOL && k < W_TOOL + 4) { static const char *TC[4] = { "tool move", "tool rot", "tool scale", "tool pivot" }; ctlCmd(TC[k - W_TOOL], r, sizeof r); edTools(); }
    else if ((k >= W_EE && k < W_EE + 12) || (k >= W_ET && k < W_ET + 3) || (k >= W_TBRE && k < W_TBRE + 3) || k == W_TSEC) askField(k);
    else if (k == W_APPLY) edApply();
    else if (k == W_GOTO) edGoto();
    else if (k == W_COPY) edCopy();
    else if (k == W_PATCH) edPatch();
    else if (k == W_ML) edModelList();
    else if (k == W_PCD) { PCDON = !PCDON; if (PCDON && SEL[0] && !strcmp(SELKIND, "2d") && !pcdNow()) H->uStatus(T("ED_PCDNONE")); edRefresh(1); }
    else if (k == W_CAM) { if (!CAMON) { CAMON = 1; edCamSend(); } else { ctlCmd("cam off", r, sizeof r); edRefresh(1); } }
    else if (k == W_CAMOFF) { ctlCmd("cam off", r, sizeof r); FREEC = 0; edRefresh(1); }
    else if (k == W_TBR) { TBRON = !TBRON; tbrSend(); }
    else if (k == W_TBRM) { static const char *TM[7] = { "ED_TBR_RAISE", "ED_TBR_LOWER", "ED_TBR_FLAT", "ED_TBR_SMOOTH", "ED_TBR_PAINT", "ED_TBR_CCUT", "ED_TBR_CFILL" }; char m[600]; size_t n = 0; for (int i = 0; i < 7; i++) n += (size_t)snprintf(m + n, sizeof m - n, "%s%s%s", i == TBRM ? "✓ " : "", T(TM[i]), i < 6 ? "\n" : ""); H->uMenu(m, tbrmPick, NULL); }
    else if (k == W_TBRSAVE) tbrSave();
    redraw();
}
static int keyCommon(const JdhInput *in) {   /* Alt+Space = 일시 정지 · F11 = 전체화면 · Esc = 전체화면 끝 */
    int sp = (in->kind == JDH_IN_KEY && in->key == ' ') || (in->kind == JDH_IN_CHAR && in->text && !strcmp(in->text, " "));
    if (sp && (in->mods & JDH_MOD_ALT) && live()) { togglePause(); return 1 | JDH_EAT; }
    int rk = (in->kind == JDH_IN_KEY && (in->key == 'r' || in->key == 'R')) || (in->kind == JDH_IN_CHAR && in->text && (!strcmp(in->text, "r") || !strcmp(in->text, "R")));
    if (rk && (in->mods & JDH_MOD_ALT) && live()) { macRec(MRECING >= 0 ? MRECING : MSEL); return 1 | JDH_EAT; }   /* Alt+R = 녹화 시작 / 끝 */
    if (in->kind != JDH_IN_KEY) return 0;
    if (FULL && in->key == JDH_K_ESC) { fullToggle(); return 1; }
    if (in->key == JDH_K_F1 + 10) { fullToggle(); return 1; }
    return 0;
}
static int inTab(const JdhInput *in, void *ud) {
    (void)ud; HitTab *t = &HTAB;
    if (in->kind == JDH_IN_MOVE) {
        if (t->down == W_MSPL) { int nw = (in->x - MSPX) * 100 / (S(100) > 0 ? S(100) : 100); if (nw < 160) nw = 160; if (nw > 640) nw = 640; if (nw != MWV) { MWV = nw; redraw(); } return 1; }
        if (t->down == W_TSL) { const Hit *h = hitOf(t, W_TSL); if (h) { TSL.pos = slPos(h, &TSL, in->x); TDRAG = 1; snprintf(TSECT, sizeof TSECT, "%.1f", TSL.pos / 10.0); } return 1; }
        if (t->down >= W_ETB && t->down < W_ETB + 4) { const Hit *h = hitOf(t, t->down); if (h) ETB[t->down - W_ETB].pos = slPos(h, &ETB[t->down - W_ETB], in->x); return 1; }
        int k = hitAt(t, in->x, in->y); if (k != t->hov) { t->hov = k; return 1; } return 0;
    }
    if (in->kind == JDH_IN_LEAVE) { t->hov = 0; return 1; }
    if (in->kind == JDH_IN_WHEEL) { int k = hitAt(t, in->x, in->y); if (k >= W_MX && k <= W_MPANE) { MPS -= in->wheel * S(40); if (MPS > MPSMAX) MPS = MPSMAX; if (MPS < 0) MPS = 0; redraw(); return 1; } return 0; }
    if (in->kind == JDH_IN_DOWN && in->button == 1) {
        int k = hitAt(t, in->x, in->y); t->down = k; if (!k) return 0;
        if (k == W_MSPL) { MSPX = in->x - S(MWV); redraw(); return 1; }
        if (k == W_TSL) { const Hit *h = hitOf(t, k); if (h) { TSL.pos = slPos(h, &TSL, in->x); TDRAG = 1; snprintf(TSECT, sizeof TSECT, "%.1f", TSL.pos / 10.0); } return 1; }
        if (k >= W_ETB && k < W_ETB + 4) { const Hit *h = hitOf(t, k); if (h) ETB[k - W_ETB].pos = slPos(h, &ETB[k - W_ETB], in->x); return 1; }
        t->down = 0; tabAct(k); return 1;
    }
    if (in->kind == JDH_IN_UP) {
        int d = t->down; t->down = 0;
        if (d == W_MSPL) { redraw(); return 1; }
        if (d == W_TSL) { TDRAG = 0; if (live() && abs(TSL.pos * 100 - (int)CT->vt) >= 100) seekTo(TSL.pos * 100); return 1; }
        if (d >= W_ETB && d < W_ETB + 4) { edCamSend(); return 1; }
        return 0;
    }
    if (in->kind == JDH_IN_KEY || in->kind == JDH_IN_CHAR) return keyCommon(in);
    return 0;
}
static unsigned LASTSIG;
static void tick(void *ud) {   /* 0.2초마다: 실행 상태 → 글 · 단추 */
    (void)ud; macIdle();
    if (!RUNNING) return;
    if (!H->running()) { onRunEnd(); return; }
    if (!live()) return;
    { static int lastFR = -1; if (lastFR < 0 || CT->fullReq < lastFR) lastFR = CT->fullReq; if (CT->fullReq != lastFR) { lastFR = CT->fullReq; fullToggle(); } }
    { static int lastRR = -1; if (lastRR < 0 || CT->recReq < lastRR) lastRR = CT->recReq; if (CT->recReq != lastRR) { lastRR = CT->recReq; if (live()) macRec(MRECING >= 0 ? MRECING : MSEL); } }   /* 게임 창 Alt+R */   /* 게임 창에서 F11 */
    if (CT->frames > 0 && !NATSHOWN) { NATSHOWN = 1; redraw(); H->uLog(T("LOG_EMBED")); }
    char w[200];
    if (CT->replaying) snprintf(w, sizeof w, T("ST_REPLAY"), CT->vt / 1000);
    else snprintf(w, sizeof w, T("ST_LINE"), CT->paused ? T("ST_P") : T("ST_R"), CT->vt / 1000, CT->macroRun ? T("ST_MACRO") : "");
    if (SPEED != 100) { size_t n = strlen(w); snprintf(w + n, sizeof w - n, " · %g×", SPEED / 100.0); }
    snprintf(WHEN, sizeof WHEN, "%s", w);
    if (EDIT) edRefresh(0);
    if (EXPON) { tsTick(); if (!CT->replaying) { mlPoll(); if (OBJP && (CT->paused || ++OBJTICK % 5 == 0)) objRefresh(0); } }
    unsigned sg = 2166136261u; for (const char *q = WHEN; *q; q++) sg = (sg ^ (unsigned char)*q) * 16777619u;
    sg = (sg ^ (unsigned)CT->pause) * 16777619u; sg = (sg ^ (unsigned)TSL.pos) * 16777619u; sg = (sg ^ (unsigned)TSL.max) * 16777619u; sg = (sg ^ (unsigned)TSL.on) * 16777619u; sg = (sg ^ (unsigned)NMT) * 16777619u;
    if (sg != LASTSIG) { LASTSIG = sg; redraw(); }
}

/* ---- 화면 해상도 (설정 「기능」 탭의 단추) ---- */
static void resPath(char *o) { const char *cd = H->uConfigDir ? H->uConfigDir() : ""; if (!cd || !*cd) { o[0] = 0; return; } snprintf(o, PN, "%s/emulator/screen.txt", cd); }
static void resLoad(void) {   /* 「가로 세로 비율가로 비율세로」 · 앞의 둘만 있는 예전 파일은 비율 16:9 */
    char p[PN]; resPath(p); if (!p[0]) return; char *b = readA(p, NULL); if (!b) return; int w = 0, h = 0, rw = 16, rh = 9, n = sscanf(b, "%d %d %d %d", &w, &h, &rw, &rh); free(b);
    if (n >= 2 && w >= 0 && h >= 0 && w <= 8192 && h <= 8192) { RESW = w; RESH = h; }
    if (n == 4 && rw >= 0 && rh >= 0 && rw <= 8192 && rh <= 8192 && !rw == !rh) { RATW = rw; RATH = rh; }
}
static void resSave(void) { char p[PN]; resPath(p); if (!p[0]) return; char d[PN]; snprintf(d, sizeof d, "%s", p); char *s = strrchr(d, '/'); if (s) { *s = 0; mkdirs(d); } char b[64]; int n = snprintf(b, sizeof b, "%d %d %d %d\n", RESW, RESH, RATW, RATH); writeA(p, b, (size_t)n); }
static void resAsk(const char *txt, void *ud) {   /* 16:9 = 비율 · 1280x720 = 픽셀 · 0 = 칸을 꽉 채움 */
    (void)ud; if (!txt) return; long v[2] = { 0, 0 }; int k = 0; const char *q = txt; if (strchr(txt, '-')) { H->uStatus(T("RES_BAD")); return; }
    while (*q && k < 2) { while (*q && !isdigit((unsigned char)*q)) q++; if (!*q) break; char *e; v[k++] = strtol(q, &e, 10); q = e; }
    long x = v[0], y = v[1]; int ratio = strchr(txt, ':') != NULL;
    int bad = !k || x > 8192 || y > 8192 || !x != !y || (x && (ratio ? x > y * 8 || y > x * 8 : x < 64 || y < 64)); if (bad) { H->uStatus(T("RES_BAD")); return; }
    if (!x) RESW = RESH = RATW = RATH = 0; else if (ratio) { RESW = RESH = 0; RATW = (int)x; RATH = (int)y; } else { RESW = (int)x; RESH = (int)y; }
    resSave(); redraw(); if (!RUNNING) tmSet(TM_RESHOT, 100, reshotTick);
    if (!x) H->uStatus(T("RES_FITSET")); else stf(T(ratio ? "RES_RATSET" : "RES_SET"), (int)x, (int)y);
}
static void openRes(void *ud) { (void)ud; char init[40]; if (RESW) snprintf(init, sizeof init, "%dx%d", RESW, RESH); else if (RATW) snprintf(init, sizeof init, "%d:%d", RATW, RATH); else strcpy(init, "0"); H->uAsk(T("RES_ASK"), init, resAsk, NULL); }

/* ---- 사건 · 시작 ---- */
static void openTab(void *ud) { (void)ud; H->cvShow(TAB, 1); if (!SHOT && !BUSY && !RUNNING) capture(); }
static int samePath(const char *a, const char *b) {
    for (; *a && *b; a++, b++) { char x = *a == '\\' ? '/' : *a, y = *b == '\\' ? '/' : *b;
#ifdef _WIN32
        x = (char)tolower((unsigned char)x); y = (char)tolower((unsigned char)y);
#endif
        if (x != y) return 0; }
    return !*a && !*b;
}
static void onEvent(int ev, const char *arg, void *ud) {
    (void)ud;
    if (ev == JDH_EV_PROJECT) { ROOT[0] = 0; PROOT[0] = 0; free(SHOT); SHOT = NULL; WHEN[0] = 0; free(MTEXT); MTEXT = NULL; MERR[0] = 0; H->cvShow(TAB, 0); WANTSHOT = 1; mredraw(); }   /* 늘 있는 탭 · 찍기는 탭을 볼 때 */
    else if (ev == JDH_EV_SAVE) {
        char mp[PN]; if (ROOT[0]) { macPath(mp, MSEL); if (arg && samePath(arg, mp)) { free(MTEXT); MTEXT = macLoad(MSEL); macCheck(); mredraw(); return; } }   /* 매크로 파일 = 그 탭에 반영 */
        WANTSHOT = 2;   /* 저장할 때마다 게임을 띄우지 않음 — 다음에 이 탭을 볼 때 한 번만 다시 찍음 */
    }
    else if (ev == JDH_EV_RUN) onRun();
    else if (ev == JDH_EV_RUNEND) onRunEnd();
    else if (ev == JDH_EV_THEME) { redraw(); mredraw(); if (OBJP) H->cvRedraw(OBJP); }
}
#ifdef _WIN32
static int onKeyW(UINT msg, WPARAM wp, LPARAM lp, HWND to, void *ud) {   /* Dev. 쪽에 포커스가 있을 때도 (게임 창 안에서는 실행기가 직접) */
    (void)to; (void)ud;
    if (msg == WM_SYSKEYDOWN && wp == VK_SPACE && live()) { if (!(lp & 0x40000000)) togglePause(); return 1; }
    if (FULL && msg == WM_KEYDOWN && wp == VK_ESCAPE) { fullToggle(); return 1; }
    if (msg == WM_KEYDOWN && wp == VK_F11 && (FULL || H->cvShown(TAB))) { fullToggle(); return 1; }
    return 0;
}
#endif
JDH_PLUGIN int emulator_ctl(const char *c, char *rep, int cap) { return ctlCmd(c, rep, cap); }   /* 실행 중인 게임에 제어 명령 (tool · sel · edit …) — 시험 · 다른 플러그인 */
/* Recorder (하위 플러그인) 가 씀: 이 프로젝트의 매크로 k (1 ~ 5) 를 실행기 입력 줄 ("ms d|u 키") 로 — 돌려줌 = 길이 · 없음 0 · 오류 -1 (err) · 칸이 작음 -2 */
JDH_PLUGIN int emulator_macro_keys(int k, char *out, int cap, char *err, int en) {
    if (err && en > 0) err[0] = 0; if (out && cap > 0) out[0] = 0;
    if (k < 1 || k > NMAC || !projRoot()) return 0;
    char *src = macLoad(k - 1); if (!src || !*src) { free(src); return 0; }
    char e[400] = ""; char *c = macCompile(src, e, sizeof e); free(src);
    if (!c) { if (err && en > 0) snprintf(err, (size_t)en, "%s", e); return -1; }
    int n = (int)strlen(c); if (n + 1 > cap) { free(c); return -2; }
    memcpy(out, c, (size_t)n + 1); free(c); return n;
}
JDH_PLUGIN void emulator_macro_name(int k, char *out, int cap) { if (!out || cap <= 0) return; out[0] = 0; if (k < 1 || k > NMAC || !projRoot()) return; macName(k - 1, out, cap); }   /* 메뉴 글 (첫 줄 주석) */
JDH_PLUGIN int emulator_res(int *w, int *h) { if (w) *w = RESW; if (h) *h = RESH; return RESW > 0 && RESH > 0; }   /* 설정의 「Emulator 화면」 해상도 (0 = 탭에 맞춤) */
JDH_PLUGIN int emulator_ui(const char *c, char *rep, int cap) {   /* 탭을 손 대신 — "click <단추 글>" · "loadpt N" · "sel" (고른 것 글) · "objects" (오브젝트 창을 엶 · 보이면 1) — 시험 */
    if (!H || !c) return 0; if (rep && cap) rep[0] = 0;
    if (!strncmp(c, "click ", 6)) { for (int i = 0; i < HTAB.n; i++) { int id = HTAB.h[i].id; if (id > 0 && id < 200 && !strcmp(LBL[id], c + 6)) { tabAct(id); return 1; } } return 0; }
    if (!strncmp(c, "loadpt ", 7)) { int k = atoi(c + 7); if (k < 1 || k > MAXPT) return 0; loadPoint(k); return 1; }
    if (!strcmp(c, "sel")) { if (rep && cap) snprintf(rep, (size_t)cap, "%s", SELLAB); return SEL[0] != 0; }
    if (!strcmp(c, "objects")) { if (!OBJP) return 0; H->cvShow(OBJP, 1); return H->cvShown(OBJP); }
    if (!strcmp(c, "pause")) { togglePause(); return 1; }
    if (!strcmp(c, "full")) { fullToggle(); return FULL; }   /* CI: 전체화면 켜기 / 끄기 (켜면 머리 단추가 숨으므로 손 대신) · 돌려준 값 = 지금 전체화면인지 */
    if (!strncmp(c, "scene ", 6)) { scRefresh(); int k = atoi(c + 6); if (k < 0 || k >= NSC) return 0; scPick(k, NULL); return 1; }   /* CI: 왼쪽 아래 장면 메뉴의 k 번째 */
    return 0;
}
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (!JDH_HAS_PORTABLE(h) || !h->cvTab || !h->uSpawn || !h->uTimer) return 0;   /* OS 공통 칸 (0.10.1 Dev.) */
    H = h; SC = h->cvScale ? h->cvScale() : 100; if (SC < 50 || SC > 400) SC = 100;
    char tmp[PN]; tmpDir(tmp, sizeof tmp);
    snprintf(BMP, sizeof BMP, "%s/jdh-emulator-%lu.bmp", tmp, pidNow());
    snprintf(CTLF, sizeof CTLF, "%s/jdh-emulator-%lu.ctl", tmp, pidNow());
    { char *z = calloc(1, sizeof(EmuCtl)); if (z) { writeA(CTLF, z, sizeof(EmuCtl)); free(z); } }
    ctlMap();
    srand((unsigned)time(NULL) ^ (unsigned)pidNow());
#ifdef _WIN32
    { char ev[8] = ""; DWORD k = GetEnvironmentVariableA("JDH_EXPERIMENTAL", ev, sizeof ev); EXPON = k && k < sizeof ev && ev[0] == '1'; }   /* 「편집」 = 시범적 기능 (Dev. 설정의 스위치가 넘겨 줌) */
#else
    { const char *ev = getenv("JDH_EXPERIMENTAL"); EXPON = ev && ev[0] == '1'; }
#endif
    TAB = h->cvTab(T("TAB"), drawTab, inTab, NULL); if (!TAB) return 0;
    if (EXPON && h->cvPanel) OBJP = h->cvPanel(T("OBJ_TITLE"), "◫", drawObj, inObj, NULL);
    resLoad();
    h->uTimer(200, tick, NULL);
    h->uCommand(T("MENU"), "Ctrl+Shift+E", openTab, NULL);
    h->uButton("▣", T("BTN_TIP"), openTab, NULL);   /* 도구 막대 「셸 열기」 왼쪽 */
    h->uOn(onEvent, NULL);
#ifdef _WIN32
    if (h->key) h->key(onKeyW, NULL);
#endif
    if (h->uSetting) h->uSetting(T("RES_BTN"), openRes, NULL);   /* 설정 「기능」 탭 */
    if (!h->uRunEnv || !h->cvNative) H->uLog(T("NO_RUNENV"));
    if (*proj()) { h->cvShow(TAB, 0); WANTSHOT = 1; }   /* 이미 프로젝트가 열려 있으면 · 찍기는 탭을 볼 때 */
    H->uLog(T("LOG_ON"));
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) { if (SPID && H) H->uSpawnKill(SPID); free(SHOT); SHOT = NULL; rmFile(BMP); ctlUnmap(); rmFile(CTLF); }
