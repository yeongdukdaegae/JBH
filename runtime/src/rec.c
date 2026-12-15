/* rec.c — (0.10.2) Recorder (Emulator 하위 플러그인) 의 녹화: 숨긴 창에 그린 프레임을 영상 파일로
 *   jdh run <프로젝트> --hide --mute --size WxH --record out.mp4 [--rec-fps 60] [--rec-kbps 8000] [--rec-macro 키.txt]
 *                      [--rec-stop 파일] [--rec-status 파일] [--rec-max ms]
 *   - 게임 시계는 걸음 시계 (빨리 감기와 같은 길 · 실제 시간을 기다리지 않음) — 프레임 시각 (1000 / fps ms 마다) 에 정확히 멈춰 그리고 읽음
 *     → 컴퓨터가 느려도 프레임이 빠지거나 겹치지 않음 · 화면에는 아무것도 보이지 않음 (렌더리스)
 *   - jaw.nowTime 도 녹화 중에는 게임 시계를 따름 (dt 를 nowTime 으로 재는 게임이 영상에서 느려지지 않게)
 *   - Windows = MP4 (H.264 · Windows 에 들어 있는 Media Foundation · mfplat/mfreadwrite 는 녹화할 때만 불러옴)
 *     그 밖 (리눅스 · Windows 에서 MF 가 안 될 때) = AVI (MJPEG · stb_image_write) — 파일 이름의 확장자를 .avi 로 바꿈
 *   - 끝: --rec-stop 파일이 생기면 (플러그인의 「중지」) · --rec-max 게임 시각 · 게임이 끝나면 — 파일을 마무리하고 끝냄
 *   - --rec-status 파일: 실제 0.3 초마다 "프레임 수 게임시각ms" (플러그인이 진행을 보여 줌)
 *   소리는 녹화하지 않음 (영상만) */
#ifndef JB_WASM
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include "stb_image_write.h"
#ifdef _WIN32
#define COBJMACROS
#include <windows.h>
#include <initguid.h>   /* MF 의 GUID 를 이 파일에 둠 (mfuuid 라이브러리 없이) */
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#endif

static struct { const char *out, *macro, *stop, *status; double fps, maxMs; int kbps, w, h; } RO = { NULL, NULL, NULL, NULL, 60, 0, 8000, 0, 0 };
int RT_REC;   /* 녹화 중 (u07_start · u01_core 의 jaw.nowTime) */
static double REC_NEXT, REC_STEP, REC_T0, REC_LASTST; static long REC_N; static int REC_DONE, REC_FAIL, REC_W, REC_H;
static char *REC_PATH;
static unsigned char *SCALED;
#ifdef _WIN32
static unsigned char *NV;
#endif

int rec_arg(const char *a, const char *v) {   /* main.c: 녹화 옵션이면 1 (v 를 씀) */
    if (!strcmp(a, "--record")) RO.out = v;
    else if (!strcmp(a, "--rec-fps")) { RO.fps = atof(v); if (RO.fps < 1) RO.fps = 1; if (RO.fps > 240) RO.fps = 240; }
    else if (!strcmp(a, "--rec-kbps")) { RO.kbps = atoi(v); if (RO.kbps < 200) RO.kbps = 200; if (RO.kbps > 200000) RO.kbps = 200000; }
    else if (!strcmp(a, "--rec-macro")) RO.macro = v;
    else if (!strcmp(a, "--rec-stop")) RO.stop = v;
    else if (!strcmp(a, "--rec-status")) RO.status = v;
    else if (!strcmp(a, "--rec-max")) RO.maxMs = atof(v);
    else return 0;
    return 1;
}

/* ---- AVI (MJPEG) ---- */
static FILE *AF; static long AMOVI; static unsigned *AIDX; static long AIDXN, AIDXC; static int AQ;
static void w32(FILE *f, unsigned v) { unsigned char b[4] = { (unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24) }; fwrite(b, 1, 4, f); }
static void w16(FILE *f, unsigned v) { unsigned char b[2] = { (unsigned char)v, (unsigned char)(v >> 8) }; fwrite(b, 1, 2, f); }
static void wcc(FILE *f, const char *c) { fwrite(c, 1, 4, f); }
static void aviHeader(FILE *f, long frames) {   /* 처음 (프레임 0) · 끝 (실제 수로 다시 씀) */
    unsigned us = (unsigned)(1e6 / RO.fps + 0.5);
    wcc(f, "RIFF"); w32(f, 0); wcc(f, "AVI ");
    wcc(f, "LIST"); w32(f, 4 + 8 + 56 + 8 + 4 + 8 + 56 + 8 + 40); wcc(f, "hdrl");
    wcc(f, "avih"); w32(f, 56); w32(f, us); w32(f, (unsigned)RO.kbps * 125); w32(f, 0); w32(f, 0x10 /* HASINDEX */); w32(f, (unsigned)frames); w32(f, 0); w32(f, 1);
    w32(f, 1 << 20); w32(f, (unsigned)REC_W); w32(f, (unsigned)REC_H); w32(f, 0); w32(f, 0); w32(f, 0); w32(f, 0);
    wcc(f, "LIST"); w32(f, 4 + 8 + 56 + 8 + 40); wcc(f, "strl");
    wcc(f, "strh"); w32(f, 56); wcc(f, "vids"); wcc(f, "MJPG"); w32(f, 0); w16(f, 0); w16(f, 0); w32(f, 0);
    w32(f, 1000); w32(f, (unsigned)(RO.fps * 1000 + 0.5)); w32(f, 0); w32(f, (unsigned)frames); w32(f, 1 << 20); w32(f, (unsigned)-1); w32(f, 0);
    w16(f, 0); w16(f, 0); w16(f, (unsigned)REC_W); w16(f, (unsigned)REC_H);
    wcc(f, "strf"); w32(f, 40); w32(f, 40); w32(f, (unsigned)REC_W); w32(f, (unsigned)REC_H); w16(f, 1); w16(f, 24); wcc(f, "MJPG"); w32(f, (unsigned)(REC_W * REC_H * 3)); w32(f, 0); w32(f, 0); w32(f, 0); w32(f, 0);
    wcc(f, "LIST"); w32(f, 0); wcc(f, "movi");
}
static void jpgOut(void *ctx, void *data, int size) { (void)ctx; fwrite(data, 1, (size_t)size, AF); }
static int aviOpen(const char *path) {
    AF = fopen(path, "wb"); if (!AF) return 0;
    AQ = RO.kbps >= 24000 ? 95 : RO.kbps >= 12000 ? 90 : RO.kbps >= 6000 ? 82 : RO.kbps >= 3000 ? 72 : 60;
    aviHeader(AF, 0); AMOVI = ftell(AF) - 4; return 1;
}
static int aviFrame(const unsigned char *rgb) {
    long at = ftell(AF); wcc(AF, "00dc"); w32(AF, 0);
    if (!stbi_write_jpg_to_func(jpgOut, NULL, REC_W, REC_H, 3, rgb, AQ)) return 0;
    long end = ftell(AF), sz = end - at - 8; if (sz & 1) { fputc(0, AF); end++; }
    fseek(AF, at + 4, SEEK_SET); w32(AF, (unsigned)sz); fseek(AF, end, SEEK_SET);
    if (AIDXN + 2 > AIDXC) { AIDXC = AIDXC ? AIDXC * 2 : 4096; AIDX = jb_realloc(AIDX, sizeof(unsigned) * AIDXC); }
    AIDX[AIDXN++] = (unsigned)(at - AMOVI); AIDX[AIDXN++] = (unsigned)sz;
    return end < 0x7F000000L;   /* 2 GB 가까이면 끝 (AVI 1.0) */
}
static void aviClose(void) {
    long moviEnd = ftell(AF);
    wcc(AF, "idx1"); w32(AF, (unsigned)(AIDXN / 2 * 16));
    for (long i = 0; i < AIDXN; i += 2) { wcc(AF, "00dc"); w32(AF, 0x10); w32(AF, AIDX[i]); w32(AF, AIDX[i + 1]); }
    long end = ftell(AF);
    fseek(AF, 0, SEEK_SET); aviHeader(AF, AIDXN / 2);
    fseek(AF, 4, SEEK_SET); w32(AF, (unsigned)(end - 8));
    fseek(AF, AMOVI - 4, SEEK_SET); w32(AF, (unsigned)(moviEnd - AMOVI));
    fclose(AF); AF = NULL; free(AIDX); AIDX = NULL; AIDXN = AIDXC = 0;
}

/* ---- MP4 (H.264 · Media Foundation · Windows) ---- */
#ifdef _WIN32
static IMFSinkWriter *MW; static DWORD MS; static int MFON;
static HRESULT (WINAPI *pMFShutdown)(void); static HRESULT (WINAPI *pMFCreateMediaType)(IMFMediaType **); static HRESULT (WINAPI *pMFCreateSample)(IMFSample **);
static HRESULT (WINAPI *pMFCreateMemoryBuffer)(DWORD, IMFMediaBuffer **); static HRESULT (WINAPI *pMFCreateAttributes)(IMFAttributes **, UINT32);
static int mfOpen(const char *path) {
    HMODULE p = LoadLibraryW(L"mfplat.dll"), r = LoadLibraryW(L"mfreadwrite.dll"), o = LoadLibraryW(L"ole32.dll"); if (!p || !r || !o) return 0;
    HRESULT (WINAPI *coInit)(void *, DWORD) = (HRESULT (WINAPI *)(void *, DWORD))GetProcAddress(o, "CoInitializeEx");
    HRESULT (WINAPI *mfStart)(ULONG, DWORD) = (HRESULT (WINAPI *)(ULONG, DWORD))GetProcAddress(p, "MFStartup");
    HRESULT (WINAPI *mkWriter)(LPCWSTR, IMFByteStream *, IMFAttributes *, IMFSinkWriter **) = (HRESULT (WINAPI *)(LPCWSTR, IMFByteStream *, IMFAttributes *, IMFSinkWriter **))GetProcAddress(r, "MFCreateSinkWriterFromURL");
    pMFShutdown = (HRESULT (WINAPI *)(void))GetProcAddress(p, "MFShutdown"); pMFCreateMediaType = (HRESULT (WINAPI *)(IMFMediaType **))GetProcAddress(p, "MFCreateMediaType");
    pMFCreateSample = (HRESULT (WINAPI *)(IMFSample **))GetProcAddress(p, "MFCreateSample"); pMFCreateMemoryBuffer = (HRESULT (WINAPI *)(DWORD, IMFMediaBuffer **))GetProcAddress(p, "MFCreateMemoryBuffer");
    pMFCreateAttributes = (HRESULT (WINAPI *)(IMFAttributes **, UINT32))GetProcAddress(p, "MFCreateAttributes");
    if (!coInit || !mfStart || !mkWriter || !pMFShutdown || !pMFCreateMediaType || !pMFCreateSample || !pMFCreateMemoryBuffer || !pMFCreateAttributes) return 0;
    coInit(NULL, 0 /* COINIT_MULTITHREADED */);
    if (FAILED(mfStart(MF_VERSION, 0))) return 0;
    MFON = 1;
    wchar_t w[1024]; MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 1024); DeleteFileW(w);
    for (int hw = 1; hw >= 0 && !MW; hw--) {   /* 그래픽 카드의 인코더 먼저 · 안 되면 소프트웨어 */
        IMFAttributes *at = NULL; pMFCreateAttributes(&at, 2);
        if (at) { IMFAttributes_SetUINT32(at, &MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, (UINT32)hw); IMFAttributes_SetUINT32(at, &MF_SINK_WRITER_DISABLE_THROTTLING, 1); }
        IMFSinkWriter *sw = NULL; IMFMediaType *ot = NULL, *it = NULL; DWORD si = 0; int ok = 0;
        if (SUCCEEDED(mkWriter(w, NULL, at, &sw)) && SUCCEEDED(pMFCreateMediaType(&ot)) && SUCCEEDED(pMFCreateMediaType(&it))) {
            UINT64 sz = ((UINT64)REC_W << 32) | (UINT32)REC_H, fr = ((UINT64)(UINT32)(RO.fps * 1000 + 0.5) << 32) | 1000u, ar = ((UINT64)1 << 32) | 1;
            IMFMediaType_SetGUID(ot, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(ot, &MF_MT_SUBTYPE, &MFVideoFormat_H264);
            IMFMediaType_SetUINT32(ot, &MF_MT_AVG_BITRATE, (UINT32)RO.kbps * 1000); IMFMediaType_SetUINT32(ot, &MF_MT_INTERLACE_MODE, 2 /* Progressive */);
            IMFMediaType_SetUINT64(ot, &MF_MT_FRAME_SIZE, sz); IMFMediaType_SetUINT64(ot, &MF_MT_FRAME_RATE, fr); IMFMediaType_SetUINT64(ot, &MF_MT_PIXEL_ASPECT_RATIO, ar);
            IMFMediaType_SetUINT32(ot, &MF_MT_YUV_MATRIX, 1 /* BT.709 */); IMFMediaType_SetUINT32(ot, &MF_MT_VIDEO_NOMINAL_RANGE, 2 /* 16-235 */);
            IMFMediaType_SetGUID(it, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(it, &MF_MT_SUBTYPE, &MFVideoFormat_NV12);
            IMFMediaType_SetUINT32(it, &MF_MT_INTERLACE_MODE, 2); IMFMediaType_SetUINT64(it, &MF_MT_FRAME_SIZE, sz); IMFMediaType_SetUINT64(it, &MF_MT_FRAME_RATE, fr); IMFMediaType_SetUINT64(it, &MF_MT_PIXEL_ASPECT_RATIO, ar);
            IMFMediaType_SetUINT32(it, &MF_MT_YUV_MATRIX, 1); IMFMediaType_SetUINT32(it, &MF_MT_VIDEO_NOMINAL_RANGE, 2);
            ok = SUCCEEDED(IMFSinkWriter_AddStream(sw, ot, &si)) && SUCCEEDED(IMFSinkWriter_SetInputMediaType(sw, si, it, NULL)) && SUCCEEDED(IMFSinkWriter_BeginWriting(sw));
        }
        if (ot) IMFMediaType_Release(ot); if (it) IMFMediaType_Release(it); if (at) IMFAttributes_Release(at);
        if (ok) { MW = sw; MS = si; } else if (sw) { IMFSinkWriter_Release(sw); DeleteFileW(w); }
    }
    return MW != NULL;
}
static int mfFrame(const unsigned char *nv, size_t n) {
    IMFMediaBuffer *b = NULL; IMFSample *s = NULL; BYTE *d = NULL; int ok = 0;
    if (SUCCEEDED(pMFCreateMemoryBuffer((DWORD)n, &b)) && SUCCEEDED(IMFMediaBuffer_Lock(b, &d, NULL, NULL))) {
        memcpy(d, nv, n); IMFMediaBuffer_Unlock(b); IMFMediaBuffer_SetCurrentLength(b, (DWORD)n);
        LONGLONG t0 = (LONGLONG)llround(REC_N * 1e7 / RO.fps), t1 = (LONGLONG)llround((REC_N + 1) * 1e7 / RO.fps);
        if (SUCCEEDED(pMFCreateSample(&s)) && SUCCEEDED(IMFSample_AddBuffer(s, b))) { IMFSample_SetSampleTime(s, t0); IMFSample_SetSampleDuration(s, t1 - t0); ok = SUCCEEDED(IMFSinkWriter_WriteSample(MW, MS, s)); }
    }
    if (s) IMFSample_Release(s); if (b) IMFMediaBuffer_Release(b);
    return ok;
}
static void mfClose(void) { if (MW) { IMFSinkWriter_Finalize(MW); IMFSinkWriter_Release(MW); MW = NULL; } if (MFON) { pMFShutdown(); MFON = 0; } }
#endif

/* ---- 화면 → 정한 크기 (상자 평균) · RGB / NV12 ---- */
static void scaleTo(const unsigned char *src, int sw, int sh, unsigned char *dst) {   /* src = RGBA · dst = RGB (REC_W × REC_H) */
    if (sw >= REC_W && sh >= REC_H && sw - REC_W <= 1 && sh - REC_H <= 1) {   /* 같은 크기 (홀수 1 픽셀 자름) = 옮기기만 */
        for (int y = 0; y < REC_H; y++) { const unsigned char *p = src + (size_t)y * sw * 4; unsigned char *o = dst + (size_t)y * REC_W * 3; for (int x = 0; x < REC_W; x++, p += 4, o += 3) { o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; } }
        return;
    }
    for (int y = 0; y < REC_H; y++) {
        int y0 = (int)((long long)y * sh / REC_H), y1 = (int)((long long)(y + 1) * sh / REC_H); if (y1 <= y0) y1 = y0 + 1; if (y1 > sh) y1 = sh;
        for (int x = 0; x < REC_W; x++) {
            int x0 = (int)((long long)x * sw / REC_W), x1 = (int)((long long)(x + 1) * sw / REC_W); if (x1 <= x0) x1 = x0 + 1; if (x1 > sw) x1 = sw;
            unsigned r = 0, g = 0, b = 0, n = 0;
            for (int yy = y0; yy < y1; yy++) { const unsigned char *p = src + ((size_t)yy * sw + x0) * 4; for (int xx = x0; xx < x1; xx++, p += 4) { r += p[0]; g += p[1]; b += p[2]; n++; } }
            unsigned char *o = dst + ((size_t)y * REC_W + x) * 3; o[0] = (unsigned char)(r / n); o[1] = (unsigned char)(g / n); o[2] = (unsigned char)(b / n);
        }
    }
}
#ifdef _WIN32
static void toNV12(const unsigned char *rgb, unsigned char *o) {   /* BT.709 · 16-235 */
    unsigned char *uv = o + (size_t)REC_W * REC_H;
    for (int y = 0; y < REC_H; y++) for (int x = 0; x < REC_W; x++) {
        const unsigned char *p = rgb + ((size_t)y * REC_W + x) * 3;
        o[(size_t)y * REC_W + x] = (unsigned char)((47 * p[0] + 157 * p[1] + 16 * p[2] + 128) / 256 + 16);
    }
    for (int y = 0; y < REC_H; y += 2) for (int x = 0; x < REC_W; x += 2) {
        int r = 0, g = 0, b = 0;
        for (int k = 0; k < 4; k++) { const unsigned char *p = rgb + ((size_t)(y + (k >> 1)) * REC_W + x + (k & 1)) * 3; r += p[0]; g += p[1]; b += p[2]; }
        r /= 4; g /= 4; b /= 4;
        int u = (-26 * r - 87 * g + 112 * b + 128) / 256 + 128, v = (112 * r - 102 * g - 10 * b + 128) / 256 + 128;
        unsigned char *q = uv + (size_t)(y / 2) * REC_W + x; q[0] = (unsigned char)(u < 0 ? 0 : u > 255 ? 255 : u); q[1] = (unsigned char)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
}
#endif

static int fexists(const char *p) { struct stat st; return p && !stat(p, &st); }
static void status(int force) {
    if (!RO.status) return;
    double m = rt_mono(); if (!force && m - REC_LASTST < 300) return; REC_LASTST = m;
    FILE *f = fopen(RO.status, "wb"); if (!f) return;
    fprintf(f, "%ld %.0f %s\n", REC_N, REC_N * 1000.0 / RO.fps, REC_DONE ? (REC_FAIL ? "fail" : "done") : "rec"); fclose(f);
}
/* main.c: emu_init 뒤 — 녹화면 걸음 시계 · 매크로 */
void rec_init(void) {
    if (!RO.out || !*RO.out) return;
    RT_REC = 1; REC_STEP = 1000.0 / RO.fps; REC_NEXT = 0;
    if (RO.stop) remove(RO.stop);
    if (RO.macro) { FILE *f = fopen(RO.macro, "rb"); if (f) { fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); if (n > 0) { char *s = jb_alloc((size_t)n + 1); size_t r = fread(s, 1, (size_t)n, f); s[r] = 0; emu_keys_add(s, 0, 1); free(s); } fclose(f); } }
    rt_fast(1);
    REC_T0 = perf_now();
    status(1);
}
/* 프레임 시각까지 남은 게임 ms (걸음을 그 앞에서 자르게 · u07_start) — 녹화가 아니면 큰 수 */
double rec_until(double now) { return RT_REC && !REC_DONE ? REC_T0 + REC_NEXT - now : 1e9; }
static void openEnc(int sw, int sh) {
    REC_W = RO.w > 0 ? RO.w : sw; REC_H = RO.h > 0 ? RO.h : sh;
    REC_W &= ~1; REC_H &= ~1; if (REC_W < 16) REC_W = 16; if (REC_H < 16) REC_H = 16;
    SCALED = jb_alloc((size_t)REC_W * REC_H * 3);
    const char *o = RO.out; size_t L = strlen(o);
#ifdef _WIN32
    int wantMp4 = !(L > 4 && (!strcmp(o + L - 4, ".avi") || !strcmp(o + L - 4, ".AVI")));
    if (wantMp4) { NV = jb_alloc((size_t)REC_W * REC_H * 3 / 2); if (mfOpen(o)) { REC_PATH = jb_strdup(o); return; } free(NV); NV = NULL;
        fprintf(stderr, "⚠ MP4 (H.264) 인코더를 쓸 수 없어 AVI (MJPEG) 로 녹화합니다\n"); }
#endif
    char *p = jb_strdup(o); char *dot = strrchr(p, '.'), *sl = strrchr(p, '/'), *bs = strrchr(p, '\\');
    if (dot && dot > (sl ? sl : p) && dot > (bs ? bs : p) && strcmp(dot, ".avi") && strcmp(dot, ".AVI")) { *dot = 0; char *q = jb_fmt("%s.avi", p); free(p); p = q; }
    else if (!dot) { char *q = jb_fmt("%s.avi", p); free(p); p = q; }
    REC_PATH = p; (void)L;
    if (!aviOpen(p)) { fprintf(stderr, "✖ 녹화 파일을 만들 수 없습니다: %s\n", p); REC_FAIL = 1; }
}
static void finish(const char *why) {
    if (REC_DONE) return; REC_DONE = 1;
#ifdef _WIN32
    if (MW) mfClose();
#endif
    if (AF) aviClose();
    status(1);
    if (REC_PATH && !REC_FAIL) printf("● 녹화를 마쳤습니다 — %ld 프레임 · %.1f초 · %s (%s)\n", REC_N, REC_N / RO.fps, REC_PATH, why);
    fflush(stdout);
}
/* 주 반복 (GIL 안): 프레임 시각이면 그리고 읽어 영상에 넣음 · 돌려줌 1 = 녹화 끝 (실행을 끝냄) */
int rec_step(void) {
    if (!RT_REC || REC_DONE) return REC_DONE;
    double now = perf_now();
    if (fexists(RO.stop)) { finish("중지"); return 1; }
    if (RO.maxMs > 0 && REC_N * REC_STEP >= RO.maxMs) { finish("길이"); return 1; }
    if (now < REC_T0 + REC_NEXT - 1e-6 || !rd_is_open()) { status(0); return 0; }
    rd_paint();
    int sw = 0, sh = 0; unsigned char *px = rd_read_pixels(&sw, &sh);
    if (!px) { REC_NEXT += REC_STEP; return 0; }
    if (!REC_W) openEnc(sw, sh);
    if (REC_FAIL) { free(px); finish("실패"); return 1; }
    scaleTo(px, sw, sh, SCALED); free(px);
    int ok;
#ifdef _WIN32
    if (MW) { toNV12(SCALED, NV); ok = mfFrame(NV, (size_t)REC_W * REC_H * 3 / 2); } else
#endif
    ok = aviFrame(SCALED);
    REC_N++; REC_NEXT = REC_N * REC_STEP;
    if (!ok) { fprintf(stderr, "✖ 녹화 파일에 쓰지 못했습니다 (디스크 · 크기 한도)\n"); finish("쓰기 실패"); return 1; }
    status(0);
    return 0;
}
void rec_end(void) { if (RT_REC) finish("실행 끝"); }   /* 게임이 끝남 (u07_start 뒤) */
#else
int RT_REC;
int rec_arg(const char *a, const char *v) { (void)a; (void)v; return 0; }
void rec_init(void) {}
double rec_until(double now) { (void)now; return 1e9; }
int rec_step(void) { return 0; }
void rec_end(void) {}
#endif
