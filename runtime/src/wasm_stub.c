/* wasm 판의 임시 자리 — 네트워크 (peer.c) 를 JS 쪽으로 옮기기 전까지 (화면 · 입력 · 소리는 render.c · audio.c + wasm_sdl.c 로 됨)
 */
#ifdef JB_WASM
#include "jb.h"
#include "rt.h"
#include <stdlib.h>
#include <stdio.h>

Value peer_query(Node *e, Env *env) { (void)env; jb_fail(e->file, e->line, "Zerver 는 아직 wasm 판에서 쓸 수 없습니다"); return v_num(0); }
int peer_stmt(Node *c, Env *env, int *st) { (void)c; (void)env; (void)st; return 0; }
#endif
