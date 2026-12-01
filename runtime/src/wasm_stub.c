/* wasm 판의 임시 자리 — 화면 (render.c) · 소리 (audio.c) · 입력 · 네트워크 (peer.c) 를 JS 쪽으로 옮기기 전까지
 *   M1 (콘솔: 검사 · 실행 · print) 만 돌릴 때 쓴다. 하나씩 JS 백엔드 (canvas · WebAudio · WebSocket) 로 바꾼다.
 */
#ifdef JB_WASM
#include "jb.h"
#include "rt.h"
#include <stdlib.h>
#include <stdio.h>

void au_break(Spk *k, int noFade) { (void)k; (void)noFade; }
int au_load(const char *path) { (void)path; return 0; }
void au_play(Spk *k, const char *path, double ms, int loops, int hasPart, double a, double e, int intro) { (void)k; (void)path; (void)ms; (void)loops; (void)hasPart; (void)a; (void)e; (void)intro; }
void au_quit(void) {}
void au_set_fade(Spk *k, int in, int ms) { (void)k; (void)in; (void)ms; }
void au_set_vol(Spk *k, int v) { (void)k; (void)v; }
void au_spatial(Spk *k, double gain, double pan) { (void)k; (void)gain; (void)pan; }
Spk *au_speaker(const char *id) { (void)id; return NULL; }
void au_stop_all(void) {}

int in_clicked(void) { return 0; }
int in_clicks(Click **out) { *out = NULL; return 0; }
int in_key(const char *canon) { (void)canon; return 0; }
void in_mouse(double *x, double *y) { *x = 0; *y = 0; }
int in_mouse_in(void) { return 0; }
int in_pointers(double (**xy)[3]) { *xy = NULL; return 0; }
int in_ptrlog(PtrEv **out) { *out = NULL; return 0; }

static int OPEN;
Img *rd_image(const char *path, int *w, int *h, int *failed) { (void)path; *w = *h = 0; if (failed) *failed = 1; return NULL; }
int rd_is_open(void) { return OPEN; }
double rd_measure(const char *t, double size) { int n = 0; for (; *t; t++) if ((*t & 0xC0) != 0x80) n++; return n * size * 0.6; }
int rd_open(void) { OPEN = 0; return 1; }
void rd_paint(void) {}
void rd_poll(void) {}
void rd_present(void) {}
void rd_quit(void) {}
void rd_screen_scale(int on) { (void)on; }
void rd_set_bg(const char *hex) { (void)hex; }
int rd_set_font(const char *path) { (void)path; return 1; }
void rd_set_resol(int n) { (void)n; }
void rd_size(double *w, double *h) { *w = 1280; *h = 720; }
typedef struct TL TL;
TL *tl_parse(const char *path, const char *text, char *err, size_t en) { (void)path; (void)text; snprintf(err, en, "타일맵은 아직 wasm 판에서 쓸 수 없습니다"); return NULL; }
Img *rd_tilemap_layer(TL *t, int li, const char *key) { (void)t; (void)li; (void)key; return NULL; }

Value peer_query(Node *e, Env *env) { (void)env; jb_fail(e->file, e->line, "Zerver 는 아직 wasm 판에서 쓸 수 없습니다"); return v_num(0); }
int peer_stmt(Node *c, Env *env, int *st) { (void)c; (void)env; (void)st; return 0; }
#endif
