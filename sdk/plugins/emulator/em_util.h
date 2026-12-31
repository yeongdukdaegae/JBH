/* em_util.h — 상태 · 파일 도구
 * emulator.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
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
#define PN 1024 /* 경로 칸 (UTF-8) */
#define NBTN 9
#define MAXPT 9
static const JdhHost *H;

/* 보이는 글 = lang/<언어>.json */
static const char *T(const char *key) {
    const char *s = H && H->uTr ? H->uTr("emulator", key) : NULL;
    return s ? s : key;
}

static void logf_(const char *fmt, ...) {
    char b[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    H->uLog(b);
}

static void stf(const char *fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    H->uStatus(b);
}

static int TAB, OBJP; /* cv 창 번호: 탭 · 오브젝트 도구 창 */
static int SC = 100; /* 화면 배율 % */

static int S(int v) { return v * SC / 100; }

static uint32_t *SHOT;
static int SW, SH; /* 미리보기 그림 (0x00RRGGBB) */
static char MSGT[2048]; /* 그림 대신 보일 글 */
static char WHEN[160]; /* 찍은 시각 · 실행 상태 */
static int BUSY, AGAIN;
/* ROOT = 설정 폴더/emulator/<id> (실행 기록 · 제어) · PROOT = 프로젝트/emulator (지점 · 매크로 · 0.10.2) */
static char BMP[PN], CTLF[PN], ROOT[PN], PROOT[PN];
/* RESW × RESH = 정한 픽셀 (0 = 없음) · RATW : RATH = 화면 비율 (0 = 칸을 꽉 채움) */
static int SPEED = 100, RUNNING, LOADPT, RESW, RESH, RATW = 16, RATH = 9;

/* aw × ah 칸에 놓을 게임 화면 크기: 정한 픽셀 (칸보다 크면 비율대로 줄임) · 없으면 비율을 지켜 가장 크게 */
static void resFit(int aw, int ah, int *w, int *h) {
    int rw = RESW > 0 && RESH > 0 ? RESW : RATW, rh = RESW > 0 && RESH > 0 ? RESH : RATH;
    *w = aw;
    *h = ah;
    if (rw <= 0 || rh <= 0) return;
    if ((long long)aw * rh > (long long)ah * rw) *w = (int)(((long long)ah * rw + rh / 2) / rh);
    else *h = (int)(((long long)aw * rh + rw / 2) / rw);
    if (RESW > 0 && RESH > 0 && *w >= RESW) {
        *w = RESW;
        *h = RESH;
    }
    if (*w < 1) *w = 1;
    if (*h < 1) *h = 1;
}

static int LASTW, LASTH; /* 탭 크기 (마지막 그림) */

/* ---- 파일 도움 (경로 = UTF-8 · Windows 는 wchar_t API) ---- */
typedef void (*DirFn)(const char *name, int dir, long long size, void *ud);
#ifdef _WIN32
static wchar_t *Wd(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = malloc((n + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    w[n] = 0;
    return w;
}

static FILE *fOpen(const char *p, const char *m) {
    wchar_t *w = Wd(p), wm[8];
    int i = 0;
    for (; m[i] && i < 7; i++) wm[i] = (wchar_t)m[i];
    wm[i] = 0;
    FILE *f = _wfopen(w, wm);
    free(w);
    return f;
}

static void mkOne(const char *p) {
    wchar_t *w = Wd(p);
    CreateDirectoryW(w, NULL);
    free(w);
}

static int attrOf(const char *p) {
    wchar_t *w = Wd(p);
    DWORD a = GetFileAttributesW(w);
    free(w);
    return a == INVALID_FILE_ATTRIBUTES ? -1 : (a & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
}

static void rmFile(const char *p) {
    wchar_t *w = Wd(p);
    SetFileAttributesW(w, FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(w);
    free(w);
}

static void rmDir(const char *p) {
    wchar_t *w = Wd(p);
    RemoveDirectoryW(w);
    free(w);
}

static void dirEach(const char *dir, DirFn fn, void *ud) {
    char pat[PN + 4];
    snprintf(pat, sizeof pat, "%s\\*", dir);
    wchar_t *w = Wd(pat);
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(w, &f);
    free(w);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        char n[PN];
        WideCharToMultiByte(CP_UTF8, 0, f.cFileName, -1, n, PN, NULL, NULL);
        n[PN - 1] = 0;
        fn(n, (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, ((long long)f.nFileSizeHigh << 32) | f.nFileSizeLow,
           ud);
    } while (FindNextFileW(h, &f));
    FindClose(h);
}

static void msleep(int ms) { Sleep(ms); }

static unsigned long pidNow(void) { return GetCurrentProcessId(); }

static void tmpDir(char *o, int n) {
    wchar_t t[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    WideCharToMultiByte(CP_UTF8, 0, t, -1, o, n, NULL, NULL);
    o[n - 1] = 0;
    size_t L = strlen(o);
    while (L && (o[L - 1] == '\\' || o[L - 1] == '/')) o[--L] = 0;
}
#else
static FILE *fOpen(const char *p, const char *m) { return fopen(p, m); }

static void mkOne(const char *p) { mkdir(p, 0755); }

static int attrOf(const char *p) {
    struct stat st;
    if (stat(p, &st)) return -1;
    return S_ISDIR(st.st_mode) ? 1 : 0;
}

static void rmFile(const char *p) { unlink(p); }

static void rmDir(const char *p) { rmdir(p); }

static void dirEach(const char *dir, DirFn fn, void *ud) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[PN * 2];
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        struct stat st;
        if (lstat(p, &st)) continue;
        fn(e->d_name, S_ISDIR(st.st_mode), (long long)st.st_size, ud);
    }
    closedir(d);
}

static void msleep(int ms) { usleep((useconds_t)ms * 1000); }

static unsigned long pidNow(void) { return (unsigned long)getpid(); }

static void tmpDir(char *o, int n) {
    const char *t = getenv("TMPDIR");
    snprintf(o, n, "%s", t && *t ? t : "/tmp");
    size_t L = strlen(o);
    while (L > 1 && o[L - 1] == '/') o[--L] = 0;
}
#endif
static int exists(const char *p) { return attrOf(p) >= 0; }

static void pjoin(char *o, const char *a, const char *b) { snprintf(o, PN, "%s/%s", a, b); }

static char *readA(const char *p, size_t *n) {
    FILE *f = fOpen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0) sz = 0;
    char *b = malloc((size_t)sz + 1);
    size_t rd = b ? fread(b, 1, (size_t)sz, f) : 0;
    fclose(f);
    if (!b) return NULL;
    b[rd] = 0;
    if (n) *n = rd;
    return b;
}

static int writeA(const char *p, const char *b, size_t n) {
    FILE *f = fOpen(p, "wb");
    if (!f) return 0;
    size_t w = n ? fwrite(b, 1, n, f) : 0;
    fclose(f);
    return w == n;
}

static void mkdirs(const char *p) {
    char t[PN];
    snprintf(t, sizeof t, "%s", p);
    size_t L = strlen(t);
    size_t st = 1;
    if (L > 2 && t[1] == ':') st = 3; /* C:\ */
    for (size_t i = st; i < L; i++)
        if (t[i] == '/' || t[i] == '\\') {
            char c = t[i];
            t[i] = 0;
            mkOne(t);
            t[i] = c;
        }
    mkOne(t);
}

static void delCb(const char *name, int dir, long long sz, void *ud);

static void delTree(const char *dir) {
    if (attrOf(dir) != 1) {
        if (exists(dir)) rmFile(dir);
        return;
    }
    dirEach(dir, delCb, (void *)dir);
    rmDir(dir);
}

static void delCb(const char *name, int dir, long long sz, void *ud) {
    (void)sz;
    char p[PN];
    pjoin(p, (const char *)ud, name);
    if (dir) delTree(p);
    else rmFile(p);
}

static int copyFile(const char *a, const char *b) {
    FILE *f = fOpen(a, "rb");
    if (!f) return 0;
    FILE *g = fOpen(b, "wb");
    if (!g) {
        fclose(f);
        return 0;
    }
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) fwrite(buf, 1, n, g);
    fclose(f);
    fclose(g);
    return 1;
}

typedef struct {
    const char *src, *dst;
} CpCtx;

static void copyTree(const char *src, const char *dst);

static void cpCb(const char *name, int dir, long long sz, void *ud) {
    (void)sz;
    CpCtx *c = ud;
    char a[PN], b[PN];
    pjoin(a, c->src, name);
    pjoin(b, c->dst, name);
    if (dir) copyTree(a, b);
    else copyFile(a, b);
}

static void copyTree(const char *src, const char *dst) {
    mkdirs(dst);
    CpCtx c = {src, dst};
    dirEach(src, cpCb, &c);
}

static void rp(char *o, const char *fmt, ...) {
    char t[PN];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    snprintf(o, PN, "%s/%s", ROOT, t);
}

/* 프로젝트/emulator/… */
static void pp(char *o, const char *fmt, ...) {
    char t[PN];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    snprintf(o, PN, "%s/%s", PROOT, t);
}

static void nowStr(char *o, int n, const char *fmt) {
    time_t t = time(NULL);
    struct tm *m = localtime(&t);
    if (m) strftime(o, (size_t)n, fmt, m);
    else o[0] = 0;
}

static unsigned long long rnd64(void) {
    static unsigned long long x;
    int loc;
    x ^= (unsigned long long)time(NULL) * 6364136223846793005ULL ^ (unsigned long long)clock() << 20 ^
         (unsigned long long)(uintptr_t)&loc ^ ((unsigned long long)pidNow() << 32);
    for (int i = 0; i < 4; i++) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        x += (unsigned long long)rand() << (i * 8);
    }
    return x ? x : 1;
}

/* ---- 제어 파일 (runtime/src/emu.c 의 EmuCtl 과 같은 배치 · Windows = 파일 매핑 · 그 밖 = mmap) ---- */
typedef struct {
    int magic;
    volatile int pause, paused, macroSeq, macroStop, macroRun;
    volatile double vt;
    volatile int replaying, pid, frames, speed;
    char macro[8192];
    /* fullReq = 게임 창에서 F11 */
    volatile int cmdSeq, cmdDone;
    char cmd[1024];
    char reply[32768];
    volatile int fullReq, recReq;
} EmuCtl;

static EmuCtl *CT;

static void ctlMap(void) {
    if (CT) return;
#ifdef _WIN32
    wchar_t *w = Wd(CTLF);
    HANDLE f =
        CreateFileW(w, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    free(w);
    if (f == INVALID_HANDLE_VALUE) return;
    HANDLE m = CreateFileMappingW(f, NULL, PAGE_READWRITE, 0, sizeof(EmuCtl), NULL);
    CloseHandle(f);
    if (!m) return;
    CT = (EmuCtl *)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(EmuCtl));
    CloseHandle(m);
#else
    int fd = open(CTLF, O_RDWR | O_CREAT, 0600);
    if (fd < 0) return;
    if (ftruncate(fd, sizeof(EmuCtl)) == 0) {
        void *p = mmap(NULL, sizeof(EmuCtl), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (p != MAP_FAILED) CT = p;
    }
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
    int sq = CT->cmdSeq + 1;
    strncpy(CT->cmd, c, sizeof CT->cmd - 1);
    CT->cmd[sizeof CT->cmd - 1] = 0;
    __sync_synchronize();
    CT->cmdSeq = sq;
    for (int i = 0; i < 200; i++) {
        if (CT->cmdDone == sq) {
            __sync_synchronize();
            if (rep) {
                strncpy(rep, CT->reply, cap - 1);
                rep[cap - 1] = 0;
            }
            return 1;
        }
        msleep(2);
    }
    return 0; /* 실행기가 바쁨 (0.4 초) */
}
