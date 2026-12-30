/* 동영상 재생 (can.setVideoPlayer · gfx/g03d_video.c 가 부름)
 *   AVI (MJPEG + PCM · MP3): 직접 풂 — 모든 판
 *   그 밖 (mp4 · webm · mov …): Windows = Media Foundation · 리눅스 · 맥 = 설치된 ffmpeg 프로그램 (파이프) · HTML · APK = 브라우저의 <video>
 *   시계 = 게임 시계 (perf_now) — 일시 정지 · 녹화에서도 맞음 (HTML 의 <video> 만 브라우저의 시계)
 *   장면: 푸는 스레드가 VQ 장 앞서 풀어 둠 · gen = 이동 · 반복마다 1 씩 (지난 것은 버림) · 반복은 끝에서 미리 처음을 풀어 끊기지 않게
 *   소리: 시작 ~ 끝을 48 kHz 스테레오로 1 초씩 (blk) 풀어 두고 vid_mix (audio.c 의 mix 가 부름) 가 게임 시계 자리에서 섞음 */
#define COBJMACROS
#include "jb.h"
#include "rt.h"
#include <SDL.h>
#include <math.h>
#include "stb_image.h"
#include "dr_mp3.h"
#ifdef JB_WASM   /* 스레드가 없음 */
#define SDL_CondBroadcast(c) ((void)(c))
#define SDL_Delay(n) ((void)0)
#endif
const unsigned char *proj_bytes(const char *path, size_t *len);
#define VR 48000
#define VQ 4
enum { VK_AVI = 1, VK_SYS, VK_WEB };
typedef struct { unsigned char *px; double t; int gen; } VF;
struct Vid {
    int kind, w, h, web, loop, play, shown, done, wait, isNew, noLen, hasA;
    double len, fps, st, en, base, t0; float vol;
    char *disk;
    const unsigned char *b; unsigned *fo, *fs; long nf, fi, curF;   /* AVI: 장면마다 자리 · 크기 */
    VF q[VQ]; int qn; unsigned char *fr[VQ + 2]; int nfr; unsigned char *cur;
    int decGen, want, eof, quit, opened; double wantPos; char err[200];
    SDL_mutex *m; SDL_cond *c; SDL_Thread *tv, *ta;
    short **blk; long nblk, aN, aIn; int aEnd; short aL[2]; double aPos;   /* aN = 풀어 둔 소리 (48 kHz 프레임 · st 부터) */
    long pidV, pidA; int fdV, fdA;
    void *mf;
    struct Vid *next;
};
static Vid *VL; static SDL_mutex *VM;   /* 섞을 것 목록 */
#define LK(v) SDL_LockMutex((v)->m)
#define UL(v) SDL_UnlockMutex((v)->m)

static int running(Vid *v) { return v->play && v->shown && !v->done && !v->wait; }
static double vclk(Vid *v) { return running(v) ? v->base + (perf_now() - v->t0) : v->base; }
static void hold(Vid *v) { v->base = vclk(v); v->t0 = perf_now(); }   /* 상태를 바꾸기 앞에 — 지금 자리에서 이어지게 */

/* ---------- 소리 ---------- */
static void aput(Vid *v, const short *s, long n, int rate, int ch) {   /* 이어지는 소리 n 프레임 → 48 kHz 스테레오 (선형) */
    if (n <= 0 || ch < 1 || rate < 1) return;
    long max = v->nblk * VR; double r = (double)rate / VR;
    for (;;) {
        long k = v->aN; if (k >= max) break;
        double p = k * r - v->aIn; long i = (long)floor(p); double f = p - i;
        if (i + 1 >= n) break;
        short *B = v->blk[k / VR]; if (!B) B = v->blk[k / VR] = jb_calloc(sizeof(short) * 2 * VR);
        for (int c = 0; c < 2; c++) {
            int cc = ch > 1 ? c : 0; double a = i < 0 ? v->aL[c] : s[i * ch + cc], b = s[(i + 1) * ch + cc];
            B[(k % VR) * 2 + c] = (short)lrint(a + (b - a) * f);
        }
        __atomic_store_n(&v->aN, k + 1, __ATOMIC_RELEASE);
    }
    v->aL[0] = s[(n - 1) * ch]; v->aL[1] = s[(n - 1) * ch + (ch > 1)]; v->aIn += n;
}
static void aRoom(Vid *v) { v->nblk = (long)ceil((v->en - v->st) / 1000) + 1; v->blk = jb_calloc(sizeof(short *) * (size_t)v->nblk); }
void vid_mix(float *out, int n) {   /* 소리 스레드 */
    if (!VM) return;
    SDL_LockMutex(VM);
    for (Vid *v = VL; v; v = v->next) {
        if (!v->blk) continue;
        LK(v); int on = running(v), loop = v->loop; double pos = vclk(v), vol = v->vol; UL(v);
        if (!on) continue;
        double want = (pos - v->st) * VR / 1000, D = (v->en - v->st) * VR / 1000, d = v->aPos - want;
        if (loop && D > 0) { if (d > D / 2) d -= D; else if (d < -D / 2) d += D; }
        if (fabs(d) > VR * 0.08) v->aPos = want < 0 ? 0 : want;
        for (int i = 0; i < n; i++) {
            if (v->aPos >= D) { if (!loop || D < 1) break; v->aPos -= D; }
            long k = (long)v->aPos; v->aPos += 1;
            if (RT_REC) for (int w = 0; w < 10000 && k >= __atomic_load_n(&v->aN, __ATOMIC_ACQUIRE) && !v->aEnd; w++) SDL_Delay(1);   /* 녹화: 풀릴 때까지 */
            if (k >= __atomic_load_n(&v->aN, __ATOMIC_ACQUIRE)) continue;
            const short *B = v->blk[k / VR]; if (!B) continue;
            out[i * 2] += (float)(B[(k % VR) * 2] / 32768.0 * vol); out[i * 2 + 1] += (float)(B[(k % VR) * 2 + 1] / 32768.0 * vol);
        }
    }
    SDL_UnlockMutex(VM);
}

/* ---------- AVI (MJPEG) ---------- */
static unsigned r32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
static unsigned r16(const unsigned char *p) { return p[0] | p[1] << 8; }
typedef struct { int vs, as, ns, mjpg, tag, ch, bits; unsigned rate; double fps; long cap; unsigned *ao, *as_; long na, capA; } AviP;
static void aviWalk(Vid *v, AviP *A, size_t i, size_t end, int dep) {
    const unsigned char *b = v->b; int cur = -1, isV = 0, isA = 0;
    while (i + 8 <= end) {
        unsigned sz = r32(b + i + 4); size_t d = i + 8, e = d + sz; if (e > end || !sz) e = sz ? end : d;
        if (!memcmp(b + i, "RIFF", 4) || !memcmp(b + i, "LIST", 4)) { if (d + 4 <= end && dep < 6) { if (!memcmp(b + d, "movi", 4) && !sz) e = end; aviWalk(v, A, d + 4, e, dep + 1); } }
        else if (!memcmp(b + i, "strh", 4) && e - d >= 28) {
            cur = A->ns++; isV = !memcmp(b + d, "vids", 4) && A->vs < 0; isA = !memcmp(b + d, "auds", 4) && A->as < 0;
            if (isV) { A->vs = cur; unsigned sc = r32(b + d + 20), ra = r32(b + d + 24); A->fps = sc ? (double)ra / sc : 0; }
            if (isA) A->as = cur;
        } else if (!memcmp(b + i, "strf", 4)) {
            if (isV && e - d >= 20) A->mjpg = !memcmp(b + d + 16, "MJPG", 4) || !memcmp(b + d + 16, "mjpg", 4);
            if (isA && e - d >= 16) { A->tag = (int)r16(b + d); A->ch = (int)r16(b + d + 2); A->rate = r32(b + d + 4); A->bits = (int)r16(b + d + 14); }
            isV = isA = 0;
        } else if (dep >= 2 && b[i] >= '0' && b[i] <= '9' && b[i + 1] >= '0' && b[i + 1] <= '9') {
            int st = (b[i] - '0') * 10 + b[i + 1] - '0';
            if (st == A->vs && b[i + 2] == 'd') {
                if (v->nf == A->cap) { A->cap = A->cap ? A->cap * 2 : 1024; v->fo = jb_realloc(v->fo, 4 * (size_t)A->cap); v->fs = jb_realloc(v->fs, 4 * (size_t)A->cap); }
                if (e == d && v->nf) { v->fo[v->nf] = v->fo[v->nf - 1]; v->fs[v->nf] = v->fs[v->nf - 1]; } else { v->fo[v->nf] = (unsigned)d; v->fs[v->nf] = (unsigned)(e - d); }   /* 빈 칸 = 앞 장면 그대로 */
                v->nf++;
            } else if (st == A->as && b[i + 2] == 'w') {
                if (A->na == A->capA) { A->capA = A->capA ? A->capA * 2 : 1024; A->ao = jb_realloc(A->ao, 4 * (size_t)A->capA); A->as_ = jb_realloc(A->as_, 4 * (size_t)A->capA); }
                A->ao[A->na] = (unsigned)d; A->as_[A->na++] = (unsigned)(e - d);
            }
        }
        i = e + (sz & 1);
    }
}
static void aviSound(Vid *v, AviP *A) {
    size_t tot = 0; for (long i = 0; i < A->na; i++) tot += A->as_[i];
    if (!tot || (A->tag != 1 && A->tag != 0x55 && A->tag != 0xFFFE) || A->ch < 1 || A->ch > 8) return;
    unsigned char *all = jb_alloc(tot); size_t o = 0; for (long i = 0; i < A->na; i++) { memcpy(all + o, v->b + A->ao[i], A->as_[i]); o += A->as_[i]; }
    short *s = NULL; long n = 0; int ch = A->ch, rate = (int)A->rate; int own = 0;
    if (A->tag == 0x55) {
        drmp3_config cf; drmp3_uint64 fr = 0; memset(&cf, 0, sizeof cf);
        s = drmp3_open_memory_and_read_pcm_frames_s16(all, tot, &cf, &fr, NULL); if (s) { n = (long)fr; ch = (int)cf.channels; rate = (int)cf.sampleRate; own = 1; }
    } else if (A->bits == 16) { s = (short *)all; n = (long)(tot / 2 / (size_t)ch); }
    else if (A->bits == 8) { s = jb_alloc(tot * 2); own = 2; for (size_t i = 0; i < tot; i++) s[i] = (short)((all[i] - 128) * 256); n = (long)(tot / (size_t)ch); }
    if (s && n > 0 && rate > 0) {
        long k = (long)(v->st * rate / 1000); if (k < n) { v->hasA = 1; aRoom(v); aput(v, s + k * ch, n - k, rate, ch); }
    }
    v->aEnd = 1; if (own == 1) drmp3_free(s, NULL); if (own == 2) free(s); free(all);
}
static int aviJpg(Vid *v, long k, unsigned char *px) {
    int w, h, n; unsigned char *p = stbi_load_from_memory(v->b + v->fo[k], (int)v->fs[k], &w, &h, &n, 4); if (!p) return 0;
    int ok = w == v->w && h == v->h; if (ok) memcpy(px, p, (size_t)w * h * 4); stbi_image_free(p); return ok;
}
static long aviAt(Vid *v, double ms) { long k = (long)floor(ms * v->fps / 1000 + 1e-6); return k < 0 ? 0 : k >= v->nf ? v->nf - 1 : k; }
static int range(Vid *v) {   /* 시작 · 끝을 길이에 맞춤 */
    if (!(v->en > 0) || v->en > v->len) v->en = v->len;
    if (v->st >= v->en) { snprintf(v->err, sizeof v->err, "시작 (%.0f ms) 이 끝 (%.0f ms) 보다 앞이어야 합니다", v->st, v->en); return 0; }
    return 1;
}
static int aviOpen(Vid *v, const char *path) {   /* 1 열림 · 0 MJPEG 이 아님 · -1 오류 (v->err) */
    size_t n; v->b = proj_bytes(path, &n); if (!v->b || n < 32 || n > 0xFFFFFFF0u || memcmp(v->b, "RIFF", 4) || memcmp(v->b + 8, "AVI ", 4)) return 0;
    AviP A; memset(&A, 0, sizeof A); A.vs = A.as = -1; aviWalk(v, &A, 0, n, 0);
    int r = 0, c;
    if (A.mjpg && v->nf && A.fps > 0 && stbi_info_from_memory(v->b + v->fo[0], (int)v->fs[0], &v->w, &v->h, &c)) {
        v->kind = VK_AVI; v->fps = A.fps; v->len = v->nf * 1000.0 / A.fps; v->curF = -1; r = range(v) ? 1 : -1;
        if (r == 1) aviSound(v, &A);
    }
    free(A.ao); free(A.as_); return r;
}

#ifndef JB_WASM
/* 디스크의 경로 — 묶인 EXE 안의 파일이면 임시 폴더에 씀 (끝날 때 지움) */
static struct { const char *path; char *tmp; } *TMPF; static int nTMPF;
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
    wchar_t w[1024], wm[8]; MultiByteToWideChar(CP_UTF8, 0, p, -1, w, 1024); MultiByteToWideChar(CP_UTF8, 0, m, -1, wm, 8); return _wfopen(w, wm);
#else
    return fopen(p, m);
#endif
}
static void tmpSweep(const char *dir) {   /* 갑자기 꺼진 게임이 남긴 임시 파일 (jbv_<프로세스>_…) 을 지움 */
#ifdef _WIN32
    wchar_t w[600], q[1200]; MultiByteToWideChar(CP_UTF8, 0, dir, -1, w, 560); swprintf(q, 1200, L"%lsjbv_*", w); WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(q, &fd); if (h == INVALID_HANDLE_VALUE) return;
    do { DWORD pid = wcstoul(fd.cFileName + 4, NULL, 10); HANDLE p = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : NULL; DWORD x = 0; int on = p && GetExitCodeProcess(p, &x) && x == STILL_ACTIVE; if (p) CloseHandle(p); if (pid && !on) { swprintf(q, 1200, L"%ls%ls", w, fd.cFileName); DeleteFileW(q); } } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir); struct dirent *e; if (!d) return;
    while ((e = readdir(d))) if (!strncmp(e->d_name, "jbv_", 4)) { int pid = atoi(e->d_name + 4); if (pid > 0 && kill(pid, 0) && errno == ESRCH) { char *t = jb_fmt("%s%s", dir, e->d_name); remove(t); free(t); } }
    closedir(d);
#endif
}
static char *diskOf(const char *path) {
    SrcFile *f = proj_file(path); if (!f) return NULL;
    char *full = jb_fmt("%s/%s", P.root, f->path); FILE *q = fopenU(full, "rb"); if (q) { fclose(q); return full; }
    free(full);
    for (int i = 0; i < nTMPF; i++) if (!strcmp(TMPF[i].path, path)) return jb_strdup(TMPF[i].tmp);
    size_t n; const unsigned char *b = proj_bytes(path, &n); if (!b) return NULL;
    char dir[1024]; const char *x = strrchr(path, '.');
#ifdef _WIN32
    wchar_t wd[512]; GetTempPathW(512, wd); WideCharToMultiByte(CP_UTF8, 0, wd, -1, dir, sizeof dir, NULL, NULL); int pid = _getpid();
#else
    const char *td = getenv("TMPDIR"); snprintf(dir, sizeof dir, "%s/", td && *td ? td : "/tmp"); int pid = (int)getpid();
#endif
    if (!nTMPF) tmpSweep(dir);
    char *t = jb_fmt("%sjbv_%d_%d%s", dir, pid, nTMPF, x ? x : ""); q = fopenU(t, "wb"); if (!q) { free(t); return NULL; }
    int ok = fwrite(b, 1, n, q) == n; fclose(q);
    TMPF = jb_realloc(TMPF, sizeof *TMPF * (size_t)(nTMPF + 1)); TMPF[nTMPF].path = jb_strdup(path); TMPF[nTMPF++].tmp = t;
    return ok ? jb_strdup(t) : NULL;
}
static void tmpClean(void) {
    for (int i = 0; i < nTMPF; i++) {
#ifdef _WIN32
        wchar_t w[1024]; MultiByteToWideChar(CP_UTF8, 0, TMPF[i].tmp, -1, w, 1024); DeleteFileW(w);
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
static HRESULT (WINAPI *mfType)(IMFMediaType **); static HRESULT (WINAPI *mfAttr)(IMFAttributes **, UINT32); static HRESULT (WINAPI *mfUrl)(LPCWSTR, IMFAttributes *, IMFSourceReader **);
static HRESULT (WINAPI *mfGo)(ULONG, DWORD); static HRESULT (WINAPI *coIn)(void *, DWORD);
static int mfLoad(void) {   /* 부른 스레드마다 COM 을 켬 */
    static int st; static SDL_SpinLock L; SDL_AtomicLock(&L);
    if (!st) {
        st = -1; HMODULE p = LoadLibraryW(L"mfplat.dll"), r = LoadLibraryW(L"mfreadwrite.dll"), o = LoadLibraryW(L"ole32.dll");
        if (p && r && o) {
            coIn = (HRESULT (WINAPI *)(void *, DWORD))GetProcAddress(o, "CoInitializeEx"); mfGo = (HRESULT (WINAPI *)(ULONG, DWORD))GetProcAddress(p, "MFStartup");
            mfType = (HRESULT (WINAPI *)(IMFMediaType **))GetProcAddress(p, "MFCreateMediaType"); mfAttr = (HRESULT (WINAPI *)(IMFAttributes **, UINT32))GetProcAddress(p, "MFCreateAttributes");
            mfUrl = (HRESULT (WINAPI *)(LPCWSTR, IMFAttributes *, IMFSourceReader **))GetProcAddress(r, "MFCreateSourceReaderFromURL");
            if (coIn && mfGo && mfType && mfAttr && mfUrl) { coIn(NULL, 0); if (SUCCEEDED(mfGo(MF_VERSION, 0))) st = 1; }
        }
    }
    SDL_AtomicUnlock(&L); if (st == 1) coIn(NULL, 0); return st == 1;
}
#define VST ((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM)
#define AST ((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM)
static IMFSourceReader *mfRd(Vid *v, DWORD st) {
    wchar_t w[1024]; MultiByteToWideChar(CP_UTF8, 0, v->disk, -1, w, 1024); for (wchar_t *q = w; *q; q++) if (*q == '/') *q = '\\';
    IMFAttributes *at = NULL; mfAttr(&at, 1); if (at) IMFAttributes_SetUINT32(at, &MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, 1);
    IMFSourceReader *r = NULL; HRESULT h = mfUrl(w, at, &r); if (at) IMFAttributes_Release(at); if (FAILED(h) || !r) return NULL;
    IMFSourceReader_SetStreamSelection(r, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (FAILED(IMFSourceReader_SetStreamSelection(r, st, TRUE))) { IMFSourceReader_Release(r); return NULL; }
    IMFMediaType *t = NULL; mfType(&t);
    IMFMediaType_SetGUID(t, &MF_MT_MAJOR_TYPE, st == VST ? &MFMediaType_Video : &MFMediaType_Audio); IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, st == VST ? &MFVideoFormat_RGB32 : &MFAudioFormat_PCM);
    if (st == AST) IMFMediaType_SetUINT32(t, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    h = IMFSourceReader_SetCurrentMediaType(r, st, NULL, t);
    if (FAILED(h) && st == VST) { IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, &MFVideoFormat_NV12); h = IMFSourceReader_SetCurrentMediaType(r, st, NULL, t); }   /* RGB 로 바꿔 주지 못하면 NV12 를 직접 바꿈 (nv12) */
    IMFMediaType_Release(t);
    if (FAILED(h)) { IMFSourceReader_Release(r); return NULL; }
    return r;
}
static void mfSeek(IMFSourceReader *r, double ms) { static const GUID Z; PROPVARIANT p; memset(&p, 0, sizeof p); p.vt = VT_I8; p.hVal.QuadPart = (LONGLONG)(ms * 1e4); IMFSourceReader_SetCurrentPosition(r, &Z, &p); }
typedef struct { IMFSourceReader *r; int stride, up, fw, fh, nv, m709; double skip; } MfV;
static void mfShape(Vid *v, MfV *M) {   /* 풀린 장면의 크기 · 줄 폭 */
    IMFMediaType *t = NULL; if (FAILED(IMFSourceReader_GetCurrentMediaType(M->r, VST, &t))) return;
    UINT64 s = 0; UINT32 k = 0; IMFMediaType_GetUINT64(t, &MF_MT_FRAME_SIZE, &s); M->fw = (int)(s >> 32); M->fh = (int)(UINT32)s;
    { GUID g; M->nv = SUCCEEDED(IMFMediaType_GetGUID(t, &MF_MT_SUBTYPE, &g)) && g.Data1 == MFVideoFormat_NV12.Data1; UINT32 m = 0; M->m709 = SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_YUV_MATRIX, &m)) && m ? m == 1 : M->fh >= 720; }
    M->stride = M->nv ? M->fw : M->fw * 4; M->up = 0; if (SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_DEFAULT_STRIDE, &k)) && k) { int q = (int)k; M->up = q < 0; M->stride = q < 0 ? -q : q; }
    IMFMediaType_Release(t); (void)v;
}
static int sysOpen(Vid *v) {
    if (!mfLoad()) { snprintf(v->err, sizeof v->err, "이 Windows 에 Media Foundation 이 없어 동영상을 풀 수 없습니다 (Windows N 판이면 「미디어 기능 팩」 을 설치하십시오)"); return 0; }
    MfV *M = v->mf = jb_calloc(sizeof(MfV)); M->r = mfRd(v, VST);
    if (!M->r) { snprintf(v->err, sizeof v->err, "이 Windows 가 풀 수 없는 동영상입니다 (H.264 로 만든 .mp4 를 권합니다)"); return 0; }
    mfShape(v, M); v->w = M->fw; v->h = M->fh; v->fps = 30;
    IMFMediaType *t = NULL;
    if (SUCCEEDED(IMFSourceReader_GetNativeMediaType(M->r, VST, 0, &t))) {   /* 1080 → 1088 처럼 늘어난 줄은 자름 */
        UINT64 s = 0; if (SUCCEEDED(IMFMediaType_GetUINT64(t, &MF_MT_FRAME_SIZE, &s)) && s) { int w = (int)(s >> 32), h = (int)(UINT32)s; if (w > 0 && w <= v->w && v->w - w < 16) v->w = w; if (h > 0 && h <= v->h && v->h - h < 16) v->h = h; }
        if (SUCCEEDED(IMFMediaType_GetUINT64(t, &MF_MT_FRAME_RATE, &s)) && (UINT32)s && (s >> 32)) v->fps = (double)(s >> 32) / (UINT32)s;
        IMFMediaType_Release(t);
    }
    PROPVARIANT p; memset(&p, 0, sizeof p); if (SUCCEEDED(IMFSourceReader_GetPresentationAttribute(M->r, (DWORD)MF_SOURCE_READER_MEDIASOURCE, &MF_PD_DURATION, &p))) v->len = (double)p.uhVal.QuadPart / 1e4;
    if (v->w < 1 || v->h < 1 || !(v->len > 0)) { snprintf(v->err, sizeof v->err, "동영상의 크기나 길이를 읽지 못했습니다"); return 0; }
    v->hasA = 1; return 1;
}
static void sysSeek(Vid *v, double ms) { MfV *M = v->mf; mfSeek(M->r, ms); M->skip = ms; }
static unsigned char c8(int x) { return (unsigned char)(x < 0 ? 0 : x > 255 ? 255 : x); }
static void nv12(const unsigned char *d, const MfV *M, int w, int h, unsigned char *o) {   /* 16-235 → RGBA (BT.709 · 601) */
    int rv = M->m709 ? 459 : 409, gu = M->m709 ? 55 : 100, gv = M->m709 ? 136 : 208, bu = M->m709 ? 541 : 516; const unsigned char *C = d + (size_t)M->stride * M->fh;
    for (int y = 0; y < h; y++) { const unsigned char *a = d + (size_t)y * M->stride, *c = C + (size_t)(y / 2) * M->stride;
        for (int x = 0; x < w; x++, o += 4) { int Y = 298 * (a[x] - 16) + 128, u = c[x & ~1] - 128, q = c[x | 1] - 128; o[0] = c8((Y + rv * q) >> 8); o[1] = c8((Y - gu * u - gv * q) >> 8); o[2] = c8((Y + bu * u) >> 8); o[3] = 255; } }
}
static int sysNext(Vid *v, unsigned char *px, double *t) {   /* 1 장면 · 0 끝 */
    MfV *M = v->mf;
    for (int g = 0; g < 100000 && !v->quit; g++) {
        DWORD fl = 0; LONGLONG ts = 0; IMFSample *s = NULL;
        if (FAILED(IMFSourceReader_ReadSample(M->r, VST, 0, NULL, &fl, &ts, &s))) return 0;
        if (fl & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) mfShape(v, M);
        if (fl & MF_SOURCE_READERF_ENDOFSTREAM) { if (s) IMFSample_Release(s); return 0; }
        if (!s) continue;
        *t = ts / 1e4;
        if (*t + 900.0 / v->fps <= M->skip) { IMFSample_Release(s); continue; }   /* 앞 키 장면부터 풂 → 그 자리까지 버림 */
        IMFMediaBuffer *b = NULL; BYTE *d = NULL; DWORD n = 0; int ok = 0;
        if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(s, &b)) && SUCCEEDED(IMFMediaBuffer_Lock(b, &d, NULL, &n))) {
            int fh = M->fh; if (M->nv) { if ((DWORD)(M->stride * fh * 3 / 2) <= n) { ok = 1; nv12(d, M, v->w, v->h, px); } }
            else if ((DWORD)(M->stride * v->h) <= n) { ok = 1;
                for (int y = 0; y < v->h; y++) { const unsigned char *a = d + (size_t)(M->up ? fh - 1 - y : y) * M->stride; unsigned char *o = px + (size_t)y * v->w * 4; if ((DWORD)(a - d) + v->w * 4 > n) break; for (int x = 0; x < v->w; x++, a += 4, o += 4) { o[0] = a[2]; o[1] = a[1]; o[2] = a[0]; o[3] = 255; } } }
            IMFMediaBuffer_Unlock(b);
        }
        if (b) IMFMediaBuffer_Release(b); IMFSample_Release(s); if (ok) return 1;
    }
    return 0;
}
static int sysSound(void *u) {
    Vid *v = u; IMFSourceReader *r = mfLoad() ? mfRd(v, AST) : NULL; if (!r) { v->aEnd = 1; return 0; }
    int ch = 2, rate = VR, bits = 16; double skip = v->st; if (v->st > 0) mfSeek(r, v->st); int first = 1;
    IMFMediaType *t = NULL; if (SUCCEEDED(IMFSourceReader_GetCurrentMediaType(r, AST, &t))) { UINT32 q; if (SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_AUDIO_NUM_CHANNELS, &q))) ch = (int)q; if (SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &q))) rate = (int)q; if (SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_AUDIO_BITS_PER_SAMPLE, &q))) bits = (int)q; IMFMediaType_Release(t); }
    while (!v->quit && bits == 16 && v->aN < v->nblk * VR) {
        DWORD fl = 0; LONGLONG ts = 0; IMFSample *s = NULL; if (FAILED(IMFSourceReader_ReadSample(r, AST, 0, NULL, &fl, &ts, &s)) || (fl & MF_SOURCE_READERF_ENDOFSTREAM)) { if (s) IMFSample_Release(s); break; }
        if (!s) continue;
        IMFMediaBuffer *b = NULL; BYTE *d = NULL; DWORD n = 0;
        if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(s, &b)) && SUCCEEDED(IMFMediaBuffer_Lock(b, &d, NULL, &n))) {
            long fr = (long)(n / 2 / (DWORD)ch), cut = 0;
            if (first) { double df = (ts / 1e4 - skip) * rate / 1000; if (df <= -fr) cut = fr; else { first = 0; if (df < 0) cut = (long)-df; else if (df >= 1) { long z = (long)df; short *q = jb_calloc((size_t)z * ch * 2); aput(v, q, z, rate, ch); free(q); } } }
            aput(v, (short *)d + cut * ch, fr - cut, rate, ch); IMFMediaBuffer_Unlock(b);
        }
        if (b) IMFMediaBuffer_Release(b); IMFSample_Release(s);
    }
    IMFSourceReader_Release(r); v->aEnd = 1; return 0;
}
static void sysKill(Vid *v) { (void)v; }
static void sysClose(Vid *v) { MfV *M = v->mf; if (M) { if (M->r) IMFSourceReader_Release(M->r); free(M); v->mf = NULL; } }
#else
/* ---------- 리눅스 · 맥: 설치된 ffmpeg 프로그램 ---------- */
#include <spawn.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <sys/wait.h>
extern char **environ;
static int ffRun(const char *const *av, int fd2, long *pid) {   /* 돌려줌: 읽을 파이프 (fd2 = 1 표준 출력 · 2 오류 출력) · -1 = 프로그램이 없음 */
    static const char *const X[] = {"ffmpeg", "/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg", "/usr/bin/ffmpeg", NULL};
    static SDL_SpinLock L; int p[2], ok = 0; pid_t id = 0;
    SDL_AtomicLock(&L);   /* 다른 ffmpeg 이 이 파이프를 물려받지 않게 */
    if (pipe(p)) { SDL_AtomicUnlock(&L); return -1; }
    fcntl(p[0], F_SETFD, FD_CLOEXEC); fcntl(p[1], F_SETFD, FD_CLOEXEC);
    posix_spawn_file_actions_t a; posix_spawn_file_actions_init(&a); posix_spawn_file_actions_addopen(&a, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&a, fd2 == 1 ? 2 : 1, "/dev/null", O_WRONLY, 0); posix_spawn_file_actions_adddup2(&a, p[1], fd2);
    for (int i = 0; X[i] && !ok; i++) ok = !posix_spawnp(&id, X[i], &a, NULL, (char *const *)av, environ);
    posix_spawn_file_actions_destroy(&a); close(p[1]); SDL_AtomicUnlock(&L);
    if (!ok) { close(p[0]); return -1; }
    *pid = id; return p[0];
}
static void ffStop(Vid *v, long *pid, int *fd) { LK(v); long p = *pid; *pid = 0; UL(v); if (p) { kill((pid_t)p, SIGKILL); waitpid((pid_t)p, NULL, 0); } if (*fd > 0) close(*fd); *fd = 0; }
static long rdFull(int fd, void *b, long n) { long k = 0; while (k < n) { ssize_t r = read(fd, (char *)b + k, (size_t)(n - k)); if (r < 0 && errno == EINTR) continue; if (r <= 0) break; k += r; } return k; }
static int sysOpen(Vid *v) {
    char *in = jb_fmt("file:%s", v->disk); const char *av[] = {"ffmpeg", "-hide_banner", "-i", in, NULL}; long pid = 0; int fd = ffRun(av, 2, &pid); free(in);
    if (fd < 0) { snprintf(v->err, sizeof v->err, "이 동영상을 풀려면 ffmpeg 프로그램이 필요합니다 (리눅스: sudo apt install ffmpeg · 맥: brew install ffmpeg · MJPEG .avi 는 없어도 됨)"); return 0; }
    static char junk[4096]; char *s = jb_alloc(65537); long n = rdFull(fd, s, 65536); s[n] = 0; while (read(fd, junk, sizeof junk) > 0) {} close(fd); waitpid((pid_t)pid, NULL, 0);
    char *d = strstr(s, "Duration: "); int hh, mm; double ss; if (d && sscanf(d + 10, "%d:%d:%lf", &hh, &mm, &ss) == 3) v->len = (hh * 3600.0 + mm * 60 + ss) * 1000;
    char *q = strstr(s, "Video: "); v->hasA = strstr(s, "Audio: ") != NULL; v->fps = 30;
    if (q) {
        char *e = strchr(q, '\n'); if (e) *e = 0;
        for (char *c = strchr(q, ','); c; c = strchr(c + 1, ',')) { int w, h; char *c1 = c; while (*++c1 == ' ') {} if (sscanf(c1, "%dx%d", &w, &h) == 2 && w > 0 && h > 0 && !v->w) { v->w = w; v->h = h; } }
        char *f = strstr(q, " fps"); if (f) { char *g = f; while (g > q && g[-1] != ' ' && g[-1] != ',') g--; double x = atof(g); if (x >= 1) v->fps = x > 60 ? 60 : x; }
        if (e) { char *r = strstr(e + 1, "rotation of "), *nx = strstr(e + 1, "Stream #"); if (r && (!nx || r < nx)) { double a = fabs(atof(r + 12)); if (a > 45 && a < 135) { int w = v->w; v->w = v->h; v->h = w; } } }   /* 세워 찍은 영상 */
    }
    free(s);
    if (!v->w) { snprintf(v->err, sizeof v->err, "동영상으로 읽을 수 없는 파일입니다"); return 0; }
    if (!(v->len > 0)) { v->len = 6 * 3600e3; v->noLen = 1; }   /* 길이가 적혀 있지 않음 — 끝까지 풀어야 앎 */
    return 1;
}
static void sysSeek(Vid *v, double ms) {
    ffStop(v, &v->pidV, &v->fdV);
    char *in = jb_fmt("file:%s", v->disk), ss[32], fr[32], sz[40]; snprintf(ss, sizeof ss, "%.3f", ms / 1000); snprintf(fr, sizeof fr, "%.5f", v->fps); snprintf(sz, sizeof sz, "scale=%d:%d", v->w, v->h);
    const char *av[] = {"ffmpeg", "-v", "error", "-ss", ss, "-i", in, "-an", "-sn", "-vf", sz, "-r", fr, "-pix_fmt", "rgba", "-f", "rawvideo", "-", NULL};
    long p = 0; int fd = ffRun(av, 1, &p); free(in); LK(v); v->pidV = p; if (v->quit && p) kill((pid_t)p, SIGKILL); UL(v); v->fdV = fd > 0 ? fd : 0; v->fi = 0;
    if (!v->mf) v->mf = jb_alloc(sizeof(double)); *(double *)v->mf = ms;
}
static int sysNext(Vid *v, unsigned char *px, double *t) {
    long n = (long)v->w * v->h * 4; if (!v->fdV || rdFull(v->fdV, px, n) < n) return 0;
    *t = *(double *)v->mf + v->fi++ * 1000.0 / v->fps; return 1;
}
static int sysSound(void *u) {
    Vid *v = u; char *in = jb_fmt("file:%s", v->disk), ss[32], tt[32]; snprintf(ss, sizeof ss, "%.3f", v->st / 1000); snprintf(tt, sizeof tt, "%.3f", (v->en - v->st) / 1000 + 0.1);
    const char *av[] = {"ffmpeg", "-v", "error", "-ss", ss, "-t", tt, "-i", in, "-vn", "-sn", "-ac", "2", "-ar", "48000", "-f", "s16le", "-", NULL};
    long p = 0; int fd = ffRun(av, 1, &p); free(in); LK(v); v->pidA = p; if (v->quit && p) kill((pid_t)p, SIGKILL); UL(v);
    if (fd > 0) { short *b = jb_alloc(4096 * 4); long n; while (!v->quit && (n = rdFull(fd, b, 4096 * 4) / 4) > 0) aput(v, b, n, VR, 2); free(b); v->fdA = fd; ffStop(v, &v->pidA, &v->fdA); }
    v->aEnd = 1; return 0;
}
static void sysKill(Vid *v) { LK(v); if (v->pidV) kill((pid_t)v->pidV, SIGKILL); if (v->pidA) kill((pid_t)v->pidA, SIGKILL); UL(v); }
static void sysClose(Vid *v) { ffStop(v, &v->pidV, &v->fdV); free(v->mf); v->mf = NULL; }
#endif

/* ---------- 푸는 스레드 ---------- */
static void vSeek(Vid *v, double ms) { if (v->kind == VK_AVI) v->fi = aviAt(v, ms); else sysSeek(v, ms); }
static int vNext(Vid *v, unsigned char *px, double *t, double pos) {
    if (v->kind == VK_SYS) { int r = sysNext(v, px, t); if (r && v->noLen == 0 && *t >= v->en) return 0; if (!r && v->noLen && !v->quit) { v->noLen = 0; if (v->fi > 0) { v->len = *(double *)v->mf + v->fi * 1000.0 / v->fps; if (v->en > v->len) v->en = v->len; } } return r; }
    if (pos >= 0) { long k = aviAt(v, pos); if (k > v->fi) v->fi = k; }   /* 늦었으면 건너뜀 (장면마다 따로 풀림) */
    for (; v->fi < v->nf; v->fi++) { *t = v->fi * 1000.0 / v->fps; if (*t >= v->en - 1e-6) return 0; if (aviJpg(v, v->fi, px)) { v->fi++; return 1; } }
    return 0;
}
static int vMain(void *u) {
    Vid *v = u;
    if (v->kind == VK_SYS) {
        int ok = sysOpen(v) && range(v);
        if (ok && v->hasA) aRoom(v);
        LK(v); v->opened = ok ? 1 : -1; SDL_CondBroadcast(v->c); UL(v); if (!ok) { sysClose(v); return 0; }
        if (v->hasA) v->ta = SDL_CreateThread(sysSound, "jb-vsound", v);
    }
    LK(v);
    while (!v->quit) {
        double sk = -1;
        if (!v->cur) { SDL_CondWaitTimeout(v->c, v->m, 50); continue; }   /* 연 쪽이 장면 버퍼 (fr · cur) 를 잡을 때까지 — 열렸다고 알린 뒤 이 스레드가 자물쇠를 먼저 다시 잡으면 fr[-1] 에 풀어 죽음 (.mp4 · Windows 에서 가끔) */
        if (v->decGen < v->want) { v->decGen = v->want; sk = v->wantPos; }
        else if (v->eof) { if (v->loop && v->decGen == v->want) { v->decGen++; sk = v->st; } else { SDL_CondWaitTimeout(v->c, v->m, 50); continue; } }
        if (sk >= 0) { v->eof = 0; int k = 0; for (int i = 0; i < v->qn; i++) if (v->q[i].gen >= v->want) v->q[k++] = v->q[i]; else v->fr[v->nfr++] = v->q[i].px; v->qn = k; UL(v); vSeek(v, sk); LK(v); continue; }
        if (v->qn == VQ) { SDL_CondWaitTimeout(v->c, v->m, 50); continue; }
        unsigned char *px = v->fr[--v->nfr]; int g = v->decGen; double pos = !RT_REC && !v->wait && g == v->want ? vclk(v) : -1, t = 0;
        UL(v); int r = vNext(v, px, &t, pos); LK(v);
        if (g < v->want || !r) { v->fr[v->nfr++] = px; if (g >= v->want) v->eof = 1; }
        else { v->q[v->qn].px = px; v->q[v->qn].t = t; v->q[v->qn++].gen = g; }
        SDL_CondBroadcast(v->c);
    }
    UL(v); if (v->kind == VK_SYS) sysClose(v); return 0;
}
#else
/* ---------- HTML · APK: 브라우저의 <video> ---------- */
#define VI(n) __attribute__((import_module("jbwg"), import_name("vid_" n)))
VI("new") int jbwg_vid_new(const void *b, int n, const char *name);
VI("get") void jbwg_vid_get(int id, double *o);   /* 상태 (0 읽는 중 · 1 준비 · −1 못 읽음) · 가로 · 세로 · 길이 · 자리 (ms) · 끝남 */
VI("set") void jbwg_vid_set(int id, int play, double vol, double seek);
VI("del") void jbwg_vid_del(int id);
static double WO[6];
#endif

static void repos(Vid *v, double ms) { v->want = (v->want > v->decGen ? v->want : v->decGen) + 1; v->wantPos = ms; v->base = ms; v->t0 = perf_now(); v->wait = 1; }   /* 잠근 채 */

Vid *vid_open(const char *path, double st, double en, char *err, size_t en_) {
    Vid *v = jb_calloc(sizeof(Vid)); v->st = st < 0 ? 0 : st; v->en = en; v->vol = 1; v->play = v->shown = 1; v->m = SDL_CreateMutex(); v->c = SDL_CreateCond(); v->base = v->st;
    if (!VM) VM = SDL_CreateMutex();
    int r = aviOpen(v, path); if (r < 0) goto bad;
#ifdef JB_WASM
    if (!r) {
        size_t n; const unsigned char *b = proj_bytes(path, &n); const char *x = strrchr(path, '.');
        if (x && !strcasecmp(x, ".avi")) { snprintf(v->err, sizeof v->err, "HTML 에서는 MJPEG 으로 만든 .avi 만 풀 수 있습니다 (.mp4 를 권합니다)"); goto bad; }
        v->kind = VK_WEB; v->web = jbwg_vid_new(b, (int)n, path); if (!v->web) { snprintf(v->err, sizeof v->err, "동영상은 브라우저에서만 볼 수 있습니다"); goto bad; }
        return v;
    }
    v->cur = jb_alloc((size_t)v->w * v->h * 4); repos(v, v->st); v->decGen = v->want;
#else
    if (!r) {
        v->kind = VK_SYS; v->disk = diskOf(path); if (!v->disk) { snprintf(v->err, sizeof v->err, "파일을 읽을 수 없습니다"); goto bad; }
        v->tv = SDL_CreateThread(vMain, "jb-video", v); if (!v->tv) goto bad;
        LK(v); for (int i = 0; !v->opened && i < 200; i++) SDL_CondWaitTimeout(v->c, v->m, 100); r = v->opened;
        if (r == 1) { for (int i = 0; i < VQ + 1; i++) v->fr[v->nfr++] = jb_alloc((size_t)v->w * v->h * 4); v->cur = jb_alloc((size_t)v->w * v->h * 4); repos(v, v->st); SDL_CondBroadcast(v->c); }
        UL(v); if (r != 1) { if (!r) snprintf(v->err, sizeof v->err, "동영상을 여는 데 너무 오래 걸립니다"); goto bad; }
    } else {
        for (int i = 0; i < VQ + 1; i++) v->fr[v->nfr++] = jb_alloc((size_t)v->w * v->h * 4); v->cur = jb_alloc((size_t)v->w * v->h * 4); repos(v, v->st);
        v->tv = SDL_CreateThread(vMain, "jb-video", v);
    }
#endif
    if (v->hasA) { au_init(); SDL_LockMutex(VM); v->next = VL; VL = v; SDL_UnlockMutex(VM); }
    return v;
bad: snprintf(err, en_, "%s", v->err); vid_close(v); return NULL;
}
void vid_close(Vid *v) {
    if (!v) return;
    if (VM) { SDL_LockMutex(VM); for (Vid **p = &VL; *p; p = &(*p)->next) if (*p == v) { *p = v->next; break; } SDL_UnlockMutex(VM); }
#ifdef JB_WASM
    if (v->web) jbwg_vid_del(v->web);
#else
    LK(v); v->quit = 1; SDL_CondBroadcast(v->c); UL(v);
    if (v->kind == VK_SYS) sysKill(v);
    if (v->tv) SDL_WaitThread(v->tv, NULL); if (v->ta) SDL_WaitThread(v->ta, NULL);
    SDL_DestroyMutex(v->m); SDL_DestroyCond(v->c);
#endif
    for (int i = 0; i < v->nfr; i++) free(v->fr[i]); for (int i = 0; i < v->qn; i++) free(v->q[i].px); free(v->cur);
    if (v->blk) { for (long i = 0; i < v->nblk; i++) free(v->blk[i]); free(v->blk); }
    free(v->fo); free(v->fs); free(v->disk); free(v);
}
#ifndef JB_WASM
void vid_quit(void) { tmpClean(); }
#else
void vid_quit(void) {}
#endif
/* 프레임마다 (메인): shown = 그 장면이 보임 (아니면 멈춰 둠) → 1 새 장면 · 2 방금 끝남 · −1 못 읽음 (HTML) */
int vid_tick(Vid *v, int shown) {
    int fl = 0;
#ifdef JB_WASM
    if (v->web) {
        jbwg_vid_get(v->web, WO); if (WO[0] < 0) { v->done = 1; return -1; } if (WO[0] < 1) return 0;
        if (!v->w) { v->w = (int)WO[1]; v->h = (int)WO[2]; v->len = WO[3]; if (!range(v)) { v->st = 0; v->en = v->len; } v->base = v->st; jbwg_vid_set(v->web, 0, v->vol, v->st); fl = 1; }
        v->shown = shown; int go = v->play && shown && !v->done; double sk = -1;
        if (v->wait) { sk = v->base; v->wait = 0; } else if (go && fl == 0) v->base = WO[4];
        if (go && !fl && sk < 0 && (WO[5] || v->base >= v->en - 1)) { if (v->loop) sk = v->base = v->st; else { v->done = 1; v->base = v->en; go = 0; fl |= 2; } }
        jbwg_vid_set(v->web, go, v->vol, sk); return fl | 1;
    }
#endif
    LK(v);
    if (shown != v->shown) { hold(v); v->shown = shown; }
#ifndef JB_WASM
    if (RT_REC && shown && !v->done) for (int w = 0; w < 2000; w++) {   /* 녹화: 이 시각의 장면이 풀릴 때까지 */
        int ok = v->eof && v->decGen >= v->want; for (int i = 0; i < v->qn; i++) if (v->q[i].gen == v->want && (v->wait || v->q[i].t > vclk(v))) ok = 1; else if (v->q[i].gen > v->want) ok = 1;
        if (!ok && v->qn == VQ) { int late = 0; for (int i = 0; i < v->qn; i++) late |= v->q[i].gen == v->want; if (!late) break; v->fr[v->nfr++] = v->cur; v->cur = v->q[0].px; memmove(v->q, v->q + 1, sizeof(VF) * (size_t)--v->qn); v->isNew = 1; }
        if (ok) break; SDL_CondBroadcast(v->c); SDL_CondWaitTimeout(v->c, v->m, 5);
    }
#endif
    double pos = vclk(v);
    if (pos >= v->en && !v->done && !v->wait) {
        if (v->loop) { double D = v->en - v->st; v->base = v->st + fmod(pos - v->st, D > 1 ? D : 1); v->t0 = perf_now(); v->want++; v->wantPos = v->st; pos = v->base; }
        else { pos = v->en; v->base = v->en; v->done = 1; fl |= 2; }
    }
#ifdef JB_WASM
    if (v->wait) { v->wait = 0; v->t0 = perf_now(); } long k = aviAt(v, pos >= v->en ? v->en - 500 / v->fps : pos); if (k != v->curF) { v->curF = k; if (aviJpg(v, k, v->cur)) fl |= 1; }
#else
    while (v->qn && (v->q[0].gen < v->want || (v->q[0].gen == v->want && (v->wait || v->q[0].t <= pos + 0.5)))) {
        VF f = v->q[0]; memmove(v->q, v->q + 1, sizeof(VF) * (size_t)--v->qn);
        if (f.gen == v->want) { v->fr[v->nfr++] = v->cur; v->cur = f.px; v->isNew = 1; if (v->wait) { v->wait = 0; v->t0 = perf_now(); break; } } else v->fr[v->nfr++] = f.px;
    }
    if (v->wait && v->eof && v->decGen >= v->want) { v->wait = 0; v->t0 = perf_now(); }
    if (v->isNew) { v->isNew = 0; fl |= 1; }
    SDL_CondBroadcast(v->c);
#endif
    UL(v); return fl;
}
void vid_play(Vid *v, int on) { LK(v); hold(v); v->play = on; UL(v); }
void vid_loop(Vid *v, int on) { LK(v); v->loop = on; if (on && v->done) { v->done = 0; repos(v, v->st); } SDL_CondBroadcast(v->c); UL(v); }
void vid_vol(Vid *v, double g) { LK(v); v->vol = (float)g; UL(v); }
void vid_seek(Vid *v, double ms) { LK(v); if (ms < v->st) ms = v->st; if (v->en > 0 && ms > v->en) ms = v->en; v->done = 0; repos(v, ms); v->curF = -1; SDL_CondBroadcast(v->c); UL(v); }
void vid_info(Vid *v, double *pos, double *len, int *done, int *w, int *h) { LK(v); double p = vclk(v); if (pos) *pos = v->en > 0 && p > v->en ? v->en : p; if (len) *len = v->noLen ? 0 : v->len; if (done) *done = v->done; if (w) *w = v->w; if (h) *h = v->h; UL(v); }
const unsigned char *vid_px(Vid *v) { return v->cur; }
int vid_web(Vid *v) { return v->web; }
