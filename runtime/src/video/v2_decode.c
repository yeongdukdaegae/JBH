/* v2_decode.c — Media Foundation · ffmpeg
 * video.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 디스크의 경로 — 묶인 EXE 안의 파일이면 임시 폴더에 씀 (끝날 때 지움) */
static struct {
    const char *path;
    char *tmp;
} *TMPF;

static int nTMPF;
#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include <unistd.h>
#include <dirent.h>
#include <signal.h>
#include <errno.h>
#endif
static FILE *fopenU(const char *p, const char *m) {
#ifdef _WIN32
    wchar_t w[1024], wm[8];
    MultiByteToWideChar(CP_UTF8, 0, p, -1, w, 1024);
    MultiByteToWideChar(CP_UTF8, 0, m, -1, wm, 8);
    return _wfopen(w, wm);
#else
    return fopen(p, m);
#endif
}

static void tmpSweep(const char *dir) { /* 갑자기 꺼진 게임이 남긴 임시 파일 (jbv_<프로세스>_…) 을 지움 */
#ifdef _WIN32
    wchar_t w[600], q[1200];
    MultiByteToWideChar(CP_UTF8, 0, dir, -1, w, 560);
    swprintf(q, 1200, L"%lsjbv_*", w);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(q, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        DWORD pid = wcstoul(fd.cFileName + 4, NULL, 10);
        HANDLE p = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : NULL;
        DWORD x = 0;
        int on = p && GetExitCodeProcess(p, &x) && x == STILL_ACTIVE;
        if (p) CloseHandle(p);
        if (pid && !on) {
            swprintf(q, 1200, L"%ls%ls", w, fd.cFileName);
            DeleteFileW(q);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir);
    struct dirent *e;
    if (!d) return;
    while ((e = readdir(d)))
        if (!strncmp(e->d_name, "jbv_", 4)) {
            int pid = atoi(e->d_name + 4);
            if (pid > 0 && kill(pid, 0) && errno == ESRCH) {
                char *t = jb_fmt("%s%s", dir, e->d_name);
                remove(t);
                free(t);
            }
        }
    closedir(d);
#endif
}

static char *diskOf(const char *path) {
    SrcFile *f = proj_file(path);
    if (!f) return NULL;
    char *full = jb_fmt("%s/%s", P.root, f->path);
    FILE *q = fopenU(full, "rb");
    if (q) {
        fclose(q);
        return full;
    }
    free(full);
    for (int i = 0; i < nTMPF; i++)
        if (!strcmp(TMPF[i].path, path)) return jb_strdup(TMPF[i].tmp);
    size_t n;
    const unsigned char *b = proj_bytes(path, &n);
    if (!b) return NULL;
    char dir[1024];
    const char *x = strrchr(path, '.');
#ifdef _WIN32
    wchar_t wd[512];
    GetTempPathW(512, wd);
    WideCharToMultiByte(CP_UTF8, 0, wd, -1, dir, sizeof dir, NULL, NULL);
    int pid = _getpid();
#else
    const char *td = getenv("TMPDIR");
    snprintf(dir, sizeof dir, "%s/", td && *td ? td : "/tmp");
    int pid = (int)getpid();
#endif
    if (!nTMPF) tmpSweep(dir);
    char *t = jb_fmt("%sjbv_%d_%d%s", dir, pid, nTMPF, x ? x : "");
    q = fopenU(t, "wb");
    if (!q) {
        free(t);
        return NULL;
    }
    int ok = fwrite(b, 1, n, q) == n;
    fclose(q);
    TMPF = jb_realloc(TMPF, sizeof *TMPF * (size_t)(nTMPF + 1));
    TMPF[nTMPF].path = jb_strdup(path);
    TMPF[nTMPF++].tmp = t;
    return ok ? jb_strdup(t) : NULL;
}

static void tmpClean(void) {
    for (int i = 0; i < nTMPF; i++) {
#ifdef _WIN32
        wchar_t w[1024];
        MultiByteToWideChar(CP_UTF8, 0, TMPF[i].tmp, -1, w, 1024);
        DeleteFileW(w);
#else
        remove(TMPF[i].tmp);
#endif
    }
    nTMPF = 0;
}

#ifdef _WIN32
/* ---------- Windows: Media Foundation (실행 때 불러옴) ---------- */
#include <initguid.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
static HRESULT(WINAPI *mfType)(IMFMediaType **);
static HRESULT(WINAPI *mfAttr)(IMFAttributes **, UINT32);
static HRESULT(WINAPI *mfUrl)(LPCWSTR, IMFAttributes *, IMFSourceReader **);
static HRESULT(WINAPI *mfGo)(ULONG, DWORD);
static HRESULT(WINAPI *coIn)(void *, DWORD);

static int mfLoad(void) { /* 부른 스레드마다 COM 을 켬 */
    static int st;
    static SDL_SpinLock L;
    SDL_AtomicLock(&L);
    if (!st) {
        st = -1;
        HMODULE p = LoadLibraryW(L"mfplat.dll"), r = LoadLibraryW(L"mfreadwrite.dll"), o = LoadLibraryW(L"ole32.dll");
        if (p && r && o) {
            coIn = (HRESULT(WINAPI *)(void *, DWORD))GetProcAddress(o, "CoInitializeEx");
            mfGo = (HRESULT(WINAPI *)(ULONG, DWORD))GetProcAddress(p, "MFStartup");
            mfType = (HRESULT(WINAPI *)(IMFMediaType **))GetProcAddress(p, "MFCreateMediaType");
            mfAttr = (HRESULT(WINAPI *)(IMFAttributes **, UINT32))GetProcAddress(p, "MFCreateAttributes");
            mfUrl = (HRESULT(WINAPI *)(LPCWSTR, IMFAttributes *, IMFSourceReader **))GetProcAddress(
                r, "MFCreateSourceReaderFromURL");
            if (coIn && mfGo && mfType && mfAttr && mfUrl) {
                coIn(NULL, 0);
                if (SUCCEEDED(mfGo(MF_VERSION, 0))) st = 1;
            }
        }
    }
    SDL_AtomicUnlock(&L);
    if (st == 1) coIn(NULL, 0);
    return st == 1;
}

#define VST ((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM)
#define AST ((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM)

static IMFSourceReader *mfRd(Vid *v, DWORD st) {
    wchar_t w[1024];
    MultiByteToWideChar(CP_UTF8, 0, v->disk, -1, w, 1024);
    for (wchar_t *q = w; *q; q++)
        if (*q == '/') *q = '\\';
    IMFAttributes *at = NULL;
    mfAttr(&at, 1);
    if (at) IMFAttributes_SetUINT32(at, &MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, 1);
    IMFSourceReader *r = NULL;
    HRESULT h = mfUrl(w, at, &r);
    if (at) IMFAttributes_Release(at);
    if (FAILED(h) || !r) return NULL;
    IMFSourceReader_SetStreamSelection(r, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (FAILED(IMFSourceReader_SetStreamSelection(r, st, TRUE))) {
        IMFSourceReader_Release(r);
        return NULL;
    }
    IMFMediaType *t = NULL;
    mfType(&t);
    IMFMediaType_SetGUID(t, &MF_MT_MAJOR_TYPE, st == VST ? &MFMediaType_Video : &MFMediaType_Audio);
    IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, st == VST ? &MFVideoFormat_RGB32 : &MFAudioFormat_PCM);
    if (st == AST) IMFMediaType_SetUINT32(t, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    h = IMFSourceReader_SetCurrentMediaType(r, st, NULL, t);
    /* RGB 로 바꿔 주지 못하면 NV12 를 직접 바꿈 (nv12) */
    if (FAILED(h) && st == VST) {
        IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, &MFVideoFormat_NV12);
        h = IMFSourceReader_SetCurrentMediaType(r, st, NULL, t);
    }
    IMFMediaType_Release(t);
    if (FAILED(h)) {
        IMFSourceReader_Release(r);
        return NULL;
    }
    return r;
}

static void mfSeek(IMFSourceReader *r, double ms) {
    static const GUID Z;
    PROPVARIANT p;
    memset(&p, 0, sizeof p);
    p.vt = VT_I8;
    p.hVal.QuadPart = (LONGLONG)(ms * 1e4);
    IMFSourceReader_SetCurrentPosition(r, &Z, &p);
}

typedef struct {
    IMFSourceReader *r;
    int stride, up, fw, fh, nv, m709;
    double skip;
} MfV;

static void mfShape(Vid *v, MfV *M) { /* 풀린 장면의 크기 · 줄 폭 */
    IMFMediaType *t = NULL;
    if (FAILED(IMFSourceReader_GetCurrentMediaType(M->r, VST, &t))) return;
    UINT64 s = 0;
    UINT32 k = 0;
    IMFMediaType_GetUINT64(t, &MF_MT_FRAME_SIZE, &s);
    M->fw = (int)(s >> 32);
    M->fh = (int)(UINT32)s;
    {
        GUID g;
        M->nv = SUCCEEDED(IMFMediaType_GetGUID(t, &MF_MT_SUBTYPE, &g)) && g.Data1 == MFVideoFormat_NV12.Data1;
        UINT32 m = 0;
        M->m709 = SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_YUV_MATRIX, &m)) && m ? m == 1 : M->fh >= 720;
    }
    M->stride = M->nv ? M->fw : M->fw * 4;
    M->up = 0;
    if (SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_DEFAULT_STRIDE, &k)) && k) {
        int q = (int)k;
        M->up = q < 0;
        M->stride = q < 0 ? -q : q;
    }
    IMFMediaType_Release(t);
    (void)v;
}

static int sysOpen(Vid *v) {
    if (!mfLoad()) {
        snprintf(
            v->err, sizeof v->err,
            "이 Windows 에 Media Foundation 이 없어 동영상을 풀 수 없습니다 (Windows N 판이면 「미디어 기능 팩」 을 설치하십시오)");
        return 0;
    }
    MfV *M = v->mf = jb_calloc(sizeof(MfV));
    M->r = mfRd(v, VST);
    if (!M->r) {
        snprintf(v->err, sizeof v->err, "이 Windows 가 풀 수 없는 동영상입니다 (H.264 로 만든 .mp4 를 권합니다)");
        return 0;
    }
    mfShape(v, M);
    v->w = M->fw;
    v->h = M->fh;
    v->fps = 30;
    IMFMediaType *t = NULL;
    if (SUCCEEDED(IMFSourceReader_GetNativeMediaType(M->r, VST, 0, &t))) { /* 1080 → 1088 처럼 늘어난 줄은 자름 */
        UINT64 s = 0;
        if (SUCCEEDED(IMFMediaType_GetUINT64(t, &MF_MT_FRAME_SIZE, &s)) && s) {
            int w = (int)(s >> 32), h = (int)(UINT32)s;
            if (w > 0 && w <= v->w && v->w - w < 16) v->w = w;
            if (h > 0 && h <= v->h && v->h - h < 16) v->h = h;
        }
        if (SUCCEEDED(IMFMediaType_GetUINT64(t, &MF_MT_FRAME_RATE, &s)) && (UINT32)s && (s >> 32))
            v->fps = (double)(s >> 32) / (UINT32)s;
        IMFMediaType_Release(t);
    }
    PROPVARIANT p;
    memset(&p, 0, sizeof p);
    if (SUCCEEDED(
            IMFSourceReader_GetPresentationAttribute(M->r, (DWORD)MF_SOURCE_READER_MEDIASOURCE, &MF_PD_DURATION, &p)))
        v->len = (double)p.uhVal.QuadPart / 1e4;
    if (v->w < 1 || v->h < 1 || !(v->len > 0)) {
        snprintf(v->err, sizeof v->err, "동영상의 크기나 길이를 읽지 못했습니다");
        return 0;
    }
    v->hasA = 1;
    return 1;
}

static void sysSeek(Vid *v, double ms) {
    MfV *M = v->mf;
    mfSeek(M->r, ms);
    M->skip = ms;
}

static unsigned char c8(int x) { return (unsigned char)(x < 0 ? 0 : x > 255 ? 255 : x); }

static void nv12(const unsigned char *d, const MfV *M, int w, int h,
                 unsigned char *o) { /* 16-235 → RGBA (BT.709 · 601) */
    int rv = M->m709 ? 459 : 409, gu = M->m709 ? 55 : 100, gv = M->m709 ? 136 : 208, bu = M->m709 ? 541 : 516;
    const unsigned char *C = d + (size_t)M->stride * M->fh;
    for (int y = 0; y < h; y++) {
        const unsigned char *a = d + (size_t)y * M->stride, *c = C + (size_t)(y / 2) * M->stride;
        for (int x = 0; x < w; x++, o += 4) {
            int Y = 298 * (a[x] - 16) + 128, u = c[x & ~1] - 128, q = c[x | 1] - 128;
            o[0] = c8((Y + rv * q) >> 8);
            o[1] = c8((Y - gu * u - gv * q) >> 8);
            o[2] = c8((Y + bu * u) >> 8);
            o[3] = 255;
        }
    }
}

static int sysNext(Vid *v, unsigned char *px, double *t) { /* 1 장면 · 0 끝 */
    MfV *M = v->mf;
    for (int g = 0; g < 100000 && !v->quit; g++) {
        DWORD fl = 0;
        LONGLONG ts = 0;
        IMFSample *s = NULL;
        if (FAILED(IMFSourceReader_ReadSample(M->r, VST, 0, NULL, &fl, &ts, &s))) return 0;
        if (fl & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) mfShape(v, M);
        if (fl & MF_SOURCE_READERF_ENDOFSTREAM) {
            if (s) IMFSample_Release(s);
            return 0;
        }
        if (!s) continue;
        *t = ts / 1e4;
        if (*t + 900.0 / v->fps <= M->skip) {
            IMFSample_Release(s);
            continue;
        } /* 앞 키 장면부터 풂 → 그 자리까지 버림 */
        IMFMediaBuffer *b = NULL;
        BYTE *d = NULL;
        DWORD n = 0;
        int ok = 0;
        if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(s, &b)) && SUCCEEDED(IMFMediaBuffer_Lock(b, &d, NULL, &n))) {
            int fh = M->fh;
            if (M->nv) {
                if ((DWORD)(M->stride * fh * 3 / 2) <= n) {
                    ok = 1;
                    nv12(d, M, v->w, v->h, px);
                }
            } else if ((DWORD)(M->stride * v->h) <= n) {
                ok = 1;
                for (int y = 0; y < v->h; y++) {
                    const unsigned char *a = d + (size_t)(M->up ? fh - 1 - y : y) * M->stride;
                    unsigned char *o = px + (size_t)y * v->w * 4;
                    if ((DWORD)(a - d) + v->w * 4 > n) break;
                    for (int x = 0; x < v->w; x++, a += 4, o += 4) {
                        o[0] = a[2];
                        o[1] = a[1];
                        o[2] = a[0];
                        o[3] = 255;
                    }
                }
            }
            IMFMediaBuffer_Unlock(b);
        }
        if (b) IMFMediaBuffer_Release(b);
        IMFSample_Release(s);
        if (ok) return 1;
    }
    return 0;
}

static int sysSound(void *u) {
    Vid *v = u;
    IMFSourceReader *r = mfLoad() ? mfRd(v, AST) : NULL;
    if (!r) {
        v->aEnd = 1;
        return 0;
    }
    int ch = 2, rate = VR, bits = 16;
    double skip = v->st;
    if (v->st > 0) mfSeek(r, v->st);
    int first = 1;
    IMFMediaType *t = NULL;
    if (SUCCEEDED(IMFSourceReader_GetCurrentMediaType(r, AST, &t))) {
        UINT32 q;
        if (SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_AUDIO_NUM_CHANNELS, &q))) ch = (int)q;
        if (SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &q))) rate = (int)q;
        if (SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_AUDIO_BITS_PER_SAMPLE, &q))) bits = (int)q;
        IMFMediaType_Release(t);
    }
    while (!v->quit && bits == 16 && v->aN < v->nblk * VR) {
        DWORD fl = 0;
        LONGLONG ts = 0;
        IMFSample *s = NULL;
        if (FAILED(IMFSourceReader_ReadSample(r, AST, 0, NULL, &fl, &ts, &s)) || (fl & MF_SOURCE_READERF_ENDOFSTREAM)) {
            if (s) IMFSample_Release(s);
            break;
        }
        if (!s) continue;
        IMFMediaBuffer *b = NULL;
        BYTE *d = NULL;
        DWORD n = 0;
        if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(s, &b)) && SUCCEEDED(IMFMediaBuffer_Lock(b, &d, NULL, &n))) {
            long fr = (long)(n / 2 / (DWORD)ch), cut = 0;
            if (first) {
                double df = (ts / 1e4 - skip) * rate / 1000;
                if (df <= -fr) cut = fr;
                else {
                    first = 0;
                    if (df < 0) cut = (long)-df;
                    else if (df >= 1) {
                        long z = (long)df;
                        short *q = jb_calloc((size_t)z * ch * 2);
                        aput(v, q, z, rate, ch);
                        free(q);
                    }
                }
            }
            aput(v, (short *)d + cut * ch, fr - cut, rate, ch);
            IMFMediaBuffer_Unlock(b);
        }
        if (b) IMFMediaBuffer_Release(b);
        IMFSample_Release(s);
    }
    IMFSourceReader_Release(r);
    v->aEnd = 1;
    return 0;
}

static void sysKill(Vid *v) { (void)v; }

static void sysClose(Vid *v) {
    MfV *M = v->mf;
    if (M) {
        if (M->r) IMFSourceReader_Release(M->r);
        free(M);
        v->mf = NULL;
    }
}
#else
/* ---------- 리눅스 · 맥: 설치된 ffmpeg 프로그램 ---------- */
#include <spawn.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <sys/wait.h>
extern char **environ;

/* 돌려줌: 읽을 파이프 (fd2 = 1 표준 출력 · 2 오류 출력) · -1 = 프로그램이 없음 */
static int ffRun(const char *const *av, int fd2, long *pid) {
    static const char *const X[] = {"ffmpeg", "/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg", "/usr/bin/ffmpeg",
                                    NULL};
    static SDL_SpinLock L;
    int p[2], ok = 0;
    pid_t id = 0;
    SDL_AtomicLock(&L); /* 다른 ffmpeg 이 이 파이프를 물려받지 않게 */
    if (pipe(p)) {
        SDL_AtomicUnlock(&L);
        return -1;
    }
    fcntl(p[0], F_SETFD, FD_CLOEXEC);
    fcntl(p[1], F_SETFD, FD_CLOEXEC);
    posix_spawn_file_actions_t a;
    posix_spawn_file_actions_init(&a);
    posix_spawn_file_actions_addopen(&a, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&a, fd2 == 1 ? 2 : 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_adddup2(&a, p[1], fd2);
    for (int i = 0; X[i] && !ok; i++) ok = !posix_spawnp(&id, X[i], &a, NULL, (char *const *)av, environ);
    posix_spawn_file_actions_destroy(&a);
    close(p[1]);
    SDL_AtomicUnlock(&L);
    if (!ok) {
        close(p[0]);
        return -1;
    }
    *pid = id;
    return p[0];
}

static void ffStop(Vid *v, long *pid, int *fd) {
    LK(v);
    long p = *pid;
    *pid = 0;
    UL(v);
    if (p) {
        kill((pid_t)p, SIGKILL);
        waitpid((pid_t)p, NULL, 0);
    }
    if (*fd > 0) close(*fd);
    *fd = 0;
}

static long rdFull(int fd, void *b, long n) {
    long k = 0;
    while (k < n) {
        ssize_t r = read(fd, (char *)b + k, (size_t)(n - k));
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        k += r;
    }
    return k;
}

static int sysOpen(Vid *v) {
    char *in = jb_fmt("file:%s", v->disk);
    const char *av[] = {"ffmpeg", "-hide_banner", "-i", in, NULL};
    long pid = 0;
    int fd = ffRun(av, 2, &pid);
    free(in);
    if (fd < 0) {
        snprintf(
            v->err, sizeof v->err,
            "이 동영상을 풀려면 ffmpeg 프로그램이 필요합니다 (리눅스: sudo apt install ffmpeg · 맥: brew install ffmpeg · MJPEG .avi 는 없어도 됨)");
        return 0;
    }
    static char junk[4096];
    char *s = jb_alloc(65537);
    long n = rdFull(fd, s, 65536);
    s[n] = 0;
    while (read(fd, junk, sizeof junk) > 0) {
    }
    close(fd);
    waitpid((pid_t)pid, NULL, 0);
    char *d = strstr(s, "Duration: ");
    int hh, mm;
    double ss;
    if (d && sscanf(d + 10, "%d:%d:%lf", &hh, &mm, &ss) == 3) v->len = (hh * 3600.0 + mm * 60 + ss) * 1000;
    char *q = strstr(s, "Video: ");
    v->hasA = strstr(s, "Audio: ") != NULL;
    v->fps = 30;
    if (q) {
        char *e = strchr(q, '\n');
        if (e) *e = 0;
        for (char *c = strchr(q, ','); c; c = strchr(c + 1, ',')) {
            int w, h;
            char *c1 = c;
            while (*++c1 == ' ') {
            }
            if (sscanf(c1, "%dx%d", &w, &h) == 2 && w > 0 && h > 0 && !v->w) {
                v->w = w;
                v->h = h;
            }
        }
        char *f = strstr(q, " fps");
        if (f) {
            char *g = f;
            while (g > q && g[-1] != ' ' && g[-1] != ',') g--;
            double x = atof(g);
            if (x >= 1) v->fps = x > 60 ? 60 : x;
        }
        /* 세워 찍은 영상 */
        if (e) {
            char *r = strstr(e + 1, "rotation of "), *nx = strstr(e + 1, "Stream #");
            if (r && (!nx || r < nx)) {
                double a = fabs(atof(r + 12));
                if (a > 45 && a < 135) {
                    int w = v->w;
                    v->w = v->h;
                    v->h = w;
                }
            }
        }
    }
    free(s);
    if (!v->w) {
        snprintf(v->err, sizeof v->err, "동영상으로 읽을 수 없는 파일입니다");
        return 0;
    }
    if (!(v->len > 0)) {
        v->len = 6 * 3600e3;
        v->noLen = 1;
    } /* 길이가 적혀 있지 않음 — 끝까지 풀어야 앎 */
    return 1;
}

static void sysSeek(Vid *v, double ms) {
    ffStop(v, &v->pidV, &v->fdV);
    char *in = jb_fmt("file:%s", v->disk), ss[32], fr[32], sz[40];
    snprintf(ss, sizeof ss, "%.3f", ms / 1000);
    snprintf(fr, sizeof fr, "%.5f", v->fps);
    snprintf(sz, sizeof sz, "scale=%d:%d", v->w, v->h);
    const char *av[] = {"ffmpeg", "-v", "error", "-ss",      ss,     "-i", in,         "-an", "-sn", "-vf",
                        sz,       "-r", fr,      "-pix_fmt", "rgba", "-f", "rawvideo", "-",   NULL};
    long p = 0;
    int fd = ffRun(av, 1, &p);
    free(in);
    LK(v);
    v->pidV = p;
    if (v->quit && p) kill((pid_t)p, SIGKILL);
    UL(v);
    v->fdV = fd > 0 ? fd : 0;
    v->fi = 0;
    if (!v->mf) v->mf = jb_alloc(sizeof(double));
    *(double *)v->mf = ms;
}

static int sysNext(Vid *v, unsigned char *px, double *t) {
    long n = (long)v->w * v->h * 4;
    if (!v->fdV || rdFull(v->fdV, px, n) < n) return 0;
    *t = *(double *)v->mf + v->fi++ * 1000.0 / v->fps;
    return 1;
}

static int sysSound(void *u) {
    Vid *v = u;
    char *in = jb_fmt("file:%s", v->disk), ss[32], tt[32];
    snprintf(ss, sizeof ss, "%.3f", v->st / 1000);
    snprintf(tt, sizeof tt, "%.3f", (v->en - v->st) / 1000 + 0.1);
    const char *av[] = {"ffmpeg", "-v",  "error", "-ss", ss,      "-t", tt,      "-i", in,  "-vn",
                        "-sn",    "-ac", "2",     "-ar", "48000", "-f", "s16le", "-",  NULL};
    long p = 0;
    int fd = ffRun(av, 1, &p);
    free(in);
    LK(v);
    v->pidA = p;
    if (v->quit && p) kill((pid_t)p, SIGKILL);
    UL(v);
    if (fd > 0) {
        short *b = jb_alloc(4096 * 4);
        long n;
        while (!v->quit && (n = rdFull(fd, b, 4096 * 4) / 4) > 0) aput(v, b, n, VR, 2);
        free(b);
        v->fdA = fd;
        ffStop(v, &v->pidA, &v->fdA);
    }
    v->aEnd = 1;
    return 0;
}

static void sysKill(Vid *v) {
    LK(v);
    if (v->pidV) kill((pid_t)v->pidV, SIGKILL);
    if (v->pidA) kill((pid_t)v->pidA, SIGKILL);
    UL(v);
}

static void sysClose(Vid *v) {
    ffStop(v, &v->pidV, &v->fdV);
    free(v->mf);
    v->mf = NULL;
}
#endif

/* ---------- 푸는 스레드 ---------- */
static void vSeek(Vid *v, double ms) {
    if (v->kind == VK_AVI) v->fi = aviAt(v, ms);
    else sysSeek(v, ms);
}

static int vNext(Vid *v, unsigned char *px, double *t, double pos) {
    if (v->kind == VK_SYS) {
        int r = sysNext(v, px, t);
        if (r && v->noLen == 0 && *t >= v->en) return 0;
        if (!r && v->noLen && !v->quit) {
            v->noLen = 0;
            if (v->fi > 0) {
                v->len = *(double *)v->mf + v->fi * 1000.0 / v->fps;
                if (v->en > v->len) v->en = v->len;
            }
        }
        return r;
    }
    if (pos >= 0) {
        long k = aviAt(v, pos);
        if (k > v->fi) v->fi = k;
    } /* 늦었으면 건너뜀 (장면마다 따로 풀림) */
    for (; v->fi < v->nf; v->fi++) {
        *t = v->fi * 1000.0 / v->fps;
        if (*t >= v->en - 1e-6) return 0;
        if (aviJpg(v, v->fi, px)) {
            v->fi++;
            return 1;
        }
    }
    return 0;
}

static int vMain(void *u) {
    Vid *v = u;
    if (v->kind == VK_SYS) {
        int ok = sysOpen(v) && range(v);
        if (ok && v->hasA) aRoom(v);
        LK(v);
        v->opened = ok ? 1 : -1;
        SDL_CondBroadcast(v->c);
        UL(v);
        if (!ok) {
            sysClose(v);
            return 0;
        }
        if (v->hasA) v->ta = SDL_CreateThread(sysSound, "jb-vsound", v);
    }
    LK(v);
    while (!v->quit) {
        double sk = -1;
        if (v->decGen < v->want) {
            v->decGen = v->want;
            sk = v->wantPos;
        } else if (v->eof) {
            if (v->loop && v->decGen == v->want) {
                v->decGen++;
                sk = v->st;
            } else {
                SDL_CondWaitTimeout(v->c, v->m, 50);
                continue;
            }
        }
        if (sk >= 0) {
            v->eof = 0;
            int k = 0;
            for (int i = 0; i < v->qn; i++)
                if (v->q[i].gen >= v->want) v->q[k++] = v->q[i];
                else v->fr[v->nfr++] = v->q[i].px;
            v->qn = k;
            UL(v);
            vSeek(v, sk);
            LK(v);
            continue;
        }
        if (v->qn == VQ) {
            SDL_CondWaitTimeout(v->c, v->m, 50);
            continue;
        }
        unsigned char *px = v->fr[--v->nfr];
        int g = v->decGen;
        double pos = !RT_REC && !v->wait && g == v->want ? vclk(v) : -1, t = 0;
        UL(v);
        int r = vNext(v, px, &t, pos);
        LK(v);
        if (g < v->want || !r) {
            v->fr[v->nfr++] = px;
            if (g >= v->want) v->eof = 1;
        } else {
            v->q[v->qn].px = px;
            v->q[v->qn].t = t;
            v->q[v->qn++].gen = g;
        }
        SDL_CondBroadcast(v->c);
    }
    UL(v);
    if (v->kind == VK_SYS) sysClose(v);
    return 0;
}
