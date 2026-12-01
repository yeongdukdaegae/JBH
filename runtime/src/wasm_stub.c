/* wasm 판의 임시 자리 — 소리 (audio.c) · 네트워크 (peer.c) 를 JS 쪽으로 옮기기 전까지 (화면 · 입력은 render.c + wasm_sdl.c 로 됨)
 *   하나씩 JS 백엔드 (WebAudio · WebSocket) 로 바꾼다.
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

Value peer_query(Node *e, Env *env) { (void)env; jb_fail(e->file, e->line, "Zerver 는 아직 wasm 판에서 쓸 수 없습니다"); return v_num(0); }
int peer_stmt(Node *c, Env *env, int *st) { (void)c; (void)env; (void)st; return 0; }
#endif
