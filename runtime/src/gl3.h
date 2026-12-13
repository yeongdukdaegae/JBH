/* gl3.h — GLManager 의 OpenGL 3.3 코어 그리기 (gl3.c · docs/design/gl3.md)
 *   render.c 가 쓰는 SDL 그리기 함수 (SDL_RenderGeometry · SDL_CreateTexture …) 를 같은 이름으로 가로챔:
 *   GR_ON 이면 gl3.c 가 GL 3.3 코어로 그리고 · 아니면 SDL 그대로 (gr_* 가 진짜 SDL 함수를 부름)
 *   GL 3.3 코어 = Windows · 리눅스 · 맥 (코어 4.1) — render.c 의 GLManager (3D · 지형 · 임포스터 …) 는 이 문맥에서 셰이더를 GLSL 330 으로 바꿔 그대로 */
#ifndef JB_GL3_H
#define JB_GL3_H
#ifndef JB_WASM
#include <SDL.h>

extern int GR_ON;   /* 1 = 이 창은 gl3.c 가 그림 */
/* 창 열기: 성공하면 창을 돌려주고 *ren 에 가짜 그리기 (gl3 의 것) · 안 되면 NULL (창도 지움 · 이유는 rt_sys) */
SDL_Window *gl3_open(const char *title, int w, int h, Uint32 flags, int vsync, SDL_Renderer **ren);
const char *gl3_info(void);   /* "OpenGL 3.3 … · 그래픽 카드" */
char *gl3_glsl(const char *src, int frag);   /* GLSL 120 → 330 core (malloc) — render.c 의 GLManager 셰이더 */
int gr_GL_BindTexture(SDL_Texture *t, float *tw, float *th);
int gr_GL_UnbindTexture(SDL_Texture *t);
int gr_SetTextureUserData(SDL_Texture *t, void *ud);
void *gr_GetTextureUserData(SDL_Texture *t);

int gr_SetRenderDrawColor(SDL_Renderer *r, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca);
int gr_SetRenderDrawBlendMode(SDL_Renderer *r, SDL_BlendMode m);
int gr_RenderClear(SDL_Renderer *r);
void gr_RenderPresent(SDL_Renderer *r);
int gr_RenderFlush(SDL_Renderer *r);
int gr_RenderDrawLinesF(SDL_Renderer *r, const SDL_FPoint *p, int n);
int gr_RenderDrawRectF(SDL_Renderer *r, const SDL_FRect *rc);
int gr_RenderFillRectF(SDL_Renderer *r, const SDL_FRect *rc);
int gr_RenderGeometry(SDL_Renderer *r, SDL_Texture *t, const SDL_Vertex *v, int nv, const int *idx, int ni);
int gr_RenderCopyF(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *src, const SDL_FRect *dst);
int gr_RenderCopy(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *src, const SDL_Rect *dst);
int gr_RenderSetScale(SDL_Renderer *r, float sx, float sy);
int gr_GetRendererOutputSize(SDL_Renderer *r, int *w, int *h);
int gr_GetRendererInfo(SDL_Renderer *r, SDL_RendererInfo *info);
int gr_RenderReadPixels(SDL_Renderer *r, const SDL_Rect *rc, Uint32 fmt, void *px, int pitch);
SDL_bool gr_RenderTargetSupported(SDL_Renderer *r);
int gr_SetRenderTarget(SDL_Renderer *r, SDL_Texture *t);
SDL_Texture *gr_GetRenderTarget(SDL_Renderer *r);
void gr_DestroyRenderer(SDL_Renderer *r);
SDL_Texture *gr_CreateTexture(SDL_Renderer *r, Uint32 fmt, int acc, int w, int h);
int gr_UpdateTexture(SDL_Texture *t, const SDL_Rect *rc, const void *px, int pitch);
void gr_DestroyTexture(SDL_Texture *t);
int gr_SetTextureScaleMode(SDL_Texture *t, SDL_ScaleMode m);
int gr_SetTextureColorMod(SDL_Texture *t, Uint8 r, Uint8 g, Uint8 b);
int gr_SetTextureAlphaMod(SDL_Texture *t, Uint8 a);
int gr_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode m);

#ifndef GL3_IMPL   /* render.c: SDL 이름을 gr_ 로 */
#define SDL_SetRenderDrawColor gr_SetRenderDrawColor
#define SDL_SetRenderDrawBlendMode gr_SetRenderDrawBlendMode
#define SDL_RenderClear gr_RenderClear
#define SDL_RenderPresent gr_RenderPresent
#define SDL_RenderFlush gr_RenderFlush
#define SDL_RenderDrawLinesF gr_RenderDrawLinesF
#define SDL_RenderDrawRectF gr_RenderDrawRectF
#define SDL_RenderFillRectF gr_RenderFillRectF
#define SDL_RenderGeometry gr_RenderGeometry
#define SDL_RenderCopyF gr_RenderCopyF
#define SDL_RenderCopy gr_RenderCopy
#define SDL_RenderSetScale gr_RenderSetScale
#define SDL_GetRendererOutputSize gr_GetRendererOutputSize
#define SDL_GetRendererInfo gr_GetRendererInfo
#define SDL_RenderReadPixels gr_RenderReadPixels
#define SDL_RenderTargetSupported gr_RenderTargetSupported
#define SDL_SetRenderTarget gr_SetRenderTarget
#define SDL_GetRenderTarget gr_GetRenderTarget
#define SDL_DestroyRenderer gr_DestroyRenderer
#define SDL_CreateTexture gr_CreateTexture
#define SDL_UpdateTexture gr_UpdateTexture
#define SDL_DestroyTexture gr_DestroyTexture
#define SDL_SetTextureScaleMode gr_SetTextureScaleMode
#define SDL_SetTextureColorMod gr_SetTextureColorMod
#define SDL_SetTextureAlphaMod gr_SetTextureAlphaMod
#define SDL_SetTextureBlendMode gr_SetTextureBlendMode
#define SDL_GL_BindTexture gr_GL_BindTexture
#define SDL_GL_UnbindTexture gr_GL_UnbindTexture
#define SDL_SetTextureUserData gr_SetTextureUserData
#define SDL_GetTextureUserData gr_GetTextureUserData
#endif
#endif
#endif
