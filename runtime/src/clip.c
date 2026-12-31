/* 클립보드 — jaw.copyText("글자"); · jaw.pasteText as ("string 변수");   EXE · HTML · APK 같은 뜻
 *   EXE (Windows): Win32 클립보드 (CF_UNICODETEXT · UTF-8 ↔ UTF-16)
 *   wasm (HTML · APK): wasm/jbw/ 의 clip_* — APK 는 실행기 (Java) 의 JBClip (ClipboardManager) · 브라우저는 navigator.clipboard
 *     (읽기는 브라우저가 허락을 물음 · 기다림 10초 · 못 읽으면 "") · 쓰기가 막히면 execCommand("copy")
 *   macOS: pbcopy / pbpaste (UTF-8)
 *   그 밖의 판 (리눅스 시험 빌드): 이 프로그램 안에서만 (시험용) */
#include "rt.h"
#ifdef _WIN32
#include <windows.h>
#undef S_OK /* winerror.h 의 S_OK 가 실행 신호 (rt.h) 를 가리지 않게 */
#endif
#include <stdlib.h>
#include <string.h>
#ifdef JB_WASM
__attribute__((import_module("jbw"), import_name("clip_set"))) int jbw_clip_set(const char *s);
__attribute__((import_module("jbw"), import_name("clip_req"))) void jbw_clip_req(void);
/* -1 기다림 · 0 못 읽음 · 1 읽음 */
__attribute__((import_module("jbw"), import_name("clip_state"))) int jbw_clip_state(void);
__attribute__((import_module("jbw"), import_name("clip_take"))) char *jbw_clip_take(
    void); /* jbw_alloc 으로 받은 글자 */
#endif
#if !defined(_WIN32) && !defined(JB_WASM)
static char *CLIP;
#endif
#if defined(__APPLE__) && !defined(JB_WASM)
#include <stdio.h>
#endif
int jb_clip_set(const char *s) {
#ifdef JB_WASM
    return jbw_clip_set(s);
#elif defined(_WIN32)
    int wl = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (wl <= 0) return 0;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)wl * sizeof(wchar_t));
    if (!h) return 0;
    wchar_t *w = (wchar_t *)GlobalLock(h);
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, wl);
    GlobalUnlock(h);
    /* 다른 프로그램이 잠깐 열고 있으면 조금 기다림 */
    for (int i = 0; i < 20; i++) {
        if (OpenClipboard(NULL)) {
            EmptyClipboard();
            int ok = SetClipboardData(CF_UNICODETEXT, h) != NULL;
            CloseClipboard();
            if (!ok) GlobalFree(h);
            return ok;
        }
        Sleep(10);
    }
    GlobalFree(h);
    return 0;
#elif defined(__APPLE__)
    FILE *f = popen("LANG=en_US.UTF-8 /usr/bin/pbcopy", "w");
    if (f) {
        fputs(s, f);
        if (pclose(f) == 0) return 1;
    }
    free(CLIP);
    CLIP = strdup(s);
    return 1;
#else
    free(CLIP);
    CLIP = strdup(s);
    return 1;
#endif
}

/* 읽기 — 없거나 못 읽으면 "" · *st 는 기다리다 멈췄을 때 (S_OK 아님) */
char *jb_clip_get(Env *env, Node *c, int *st) {
    *st = S_OK;
#ifdef JB_WASM
    extern int rt_peer_sleep(double ms, Env *env, Node *c);
    jbw_clip_req();
    double t0 = perf_now();
    int s;
    while ((s = jbw_clip_state()) < 0 && perf_now() - t0 < 10000) {
        int r = rt_peer_sleep(16, env, c);
        if (r != S_OK) {
            *st = r;
            return jb_strdup("");
        }
    }
    if (s != 1) return jb_strdup("");
    char *t = jbw_clip_take();
    return t ? t : jb_strdup("");
#elif defined(_WIN32)
    (void)env;
    (void)c;
    char *out = NULL;
    for (int i = 0; i < 20 && !out; i++) {
        if (!OpenClipboard(NULL)) {
            Sleep(10);
            continue;
        }
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        const wchar_t *w = h ? (const wchar_t *)GlobalLock(h) : NULL;
        if (w) {
            int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
            out = jb_alloc(n > 0 ? (size_t)n : 1);
            out[0] = 0;
            if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w, -1, out, n, NULL, NULL);
            GlobalUnlock(h);
        } else out = jb_strdup("");
        CloseClipboard();
    }
    return out ? out : jb_strdup("");
#elif defined(__APPLE__)
    (void)env;
    (void)c;
    FILE *f = popen("LANG=en_US.UTF-8 /usr/bin/pbpaste", "r");
    if (f) {
        size_t cap = 256, n = 0, k;
        char *out = jb_alloc(cap);
        while ((k = fread(out + n, 1, cap - n - 1, f)) > 0) {
            n += k;
            if (n + 1 >= cap) {
                char *o2 = jb_alloc(cap * 2);
                memcpy(o2, out, n);
                free(out);
                out = o2;
                cap *= 2;
            }
        }
        out[n] = 0;
        if (pclose(f) == 0) return out;
        free(out);
    }
    return jb_strdup(CLIP ? CLIP : "");
#else
    (void)env;
    (void)c;
    return jb_strdup(CLIP ? CLIP : "");
#endif
}
