/* 글자 입력 — jaw.textInput(1); · jaw.setInput("글자"); · 값 jaw.inputText (친 글자 · 조합 중 포함) · jaw.inputDone
 *   (Enter → 1 · setInput 까지)
 *   Enter 를 누른 뒤에는 jaw.setInput 을 부를 때까지 더 받지 않음 (그 줄을 꺼내기 전에 다음 글자가 붙지 않게)
 *   기기의 입력기를 그대로 씀 (한글 등) — 휴대폰 (HTML · APK) 은 켜 두면 화면을 누를 때 화면 키보드가 뜸
 *   EXE: SDL 의 글자 입력 (SDL_TEXTINPUT · 조합 중 SDL_TEXTEDITING) · Backspace · Enter · Ctrl+V 붙여넣기 · Ctrl+C
 *     입력 줄 복사 (render.c 가 부름)
 *   wasm (HTML · APK): wasm/jbw/ 가 보이지 않는 글자 칸 (textarea) 을 두고 그 내용을 jbw_ti_text 로 알려 줌 · Enter =
 *     jbw_ti_enter */
#include "rt.h"
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
static pthread_mutex_t TIM = PTHREAD_MUTEX_INITIALIZER;
static int TI_ON, TI_DONE;
static char *TI_TEXT, *TI_COMP;
#ifdef JB_WASM
/* 켜기 · 끄기 · 글자 칸의 내용 (NULL = 그대로) */
__attribute__((import_module("jbw"), import_name("ti_set"))) void jbw_ti_set(int on, const char *text);
#define WEXPORT(n) __attribute__((export_name(n)))

WEXPORT("jbw_ti_text") void jbw_ti_text(const char *s) {
    pthread_mutex_lock(&TIM);
    free(TI_TEXT);
    TI_TEXT = jb_strdup(s ? s : "");
    pthread_mutex_unlock(&TIM);
}

WEXPORT("jbw_ti_enter") void jbw_ti_enter(void) { TI_DONE = 1; }
#endif
int ti_on(void) { return TI_ON; }

void ti_enable(int on) {
    TI_ON = on != 0;
#ifdef JB_WASM
    jbw_ti_set(TI_ON, NULL);
#endif
}

void ti_set(const char *s) {
    pthread_mutex_lock(&TIM);
    free(TI_TEXT);
    TI_TEXT = jb_strdup(s ? s : "");
    free(TI_COMP);
    TI_COMP = NULL;
    TI_DONE = 0;
    pthread_mutex_unlock(&TIM);
#ifdef JB_WASM
    jbw_ti_set(TI_ON, s ? s : "");
#endif
}

char *ti_text(void) { /* 친 글자 + 조합 중인 글자 (malloc) */
    pthread_mutex_lock(&TIM);
    const char *a = TI_TEXT ? TI_TEXT : "", *b = TI_COMP ? TI_COMP : "";
    size_t la = strlen(a), lb = strlen(b);
    char *o = jb_alloc(la + lb + 1);
    memcpy(o, a, la);
    memcpy(o + la, b, lb + 1);
    pthread_mutex_unlock(&TIM);
    return o;
}

int ti_done(void) { return TI_DONE; }

/* EXE (render.c) 쪽 — 켜져 있을 때만 */
void ti_append(const char *s) {
    if (!TI_ON || !s || TI_DONE)
        return; /* Enter 뒤에는 jaw.setInput 까지 받지 않음 (그 줄이 꺼내지기 전에 붙지 않게) */
    pthread_mutex_lock(&TIM);
    size_t la = TI_TEXT ? strlen(TI_TEXT) : 0, lb = strlen(s);
    if (la + lb < 65536) {
        char *o = jb_alloc(la + lb + 1);
        if (la) memcpy(o, TI_TEXT, la);
        memcpy(o + la, s, lb + 1);
        free(TI_TEXT);
        TI_TEXT = o;
    }
    free(TI_COMP);
    TI_COMP = NULL;
    pthread_mutex_unlock(&TIM);
}

void ti_compose(const char *s) {
    if (!TI_ON) return;
    pthread_mutex_lock(&TIM);
    free(TI_COMP);
    TI_COMP = s && *s ? jb_strdup(s) : NULL;
    pthread_mutex_unlock(&TIM);
}

void ti_backspace(void) { /* 마지막 글자 하나 (UTF-8) */
    if (!TI_ON || TI_DONE) return;
    pthread_mutex_lock(&TIM);
    if (TI_TEXT) {
        size_t n = strlen(TI_TEXT);
        while (n > 0) {
            n--;
            if (((unsigned char)TI_TEXT[n] & 0xC0) != 0x80) break;
        }
        TI_TEXT[n] = 0;
    }
    pthread_mutex_unlock(&TIM);
}

void ti_enter(void) {
    if (TI_ON) TI_DONE = 1;
}
