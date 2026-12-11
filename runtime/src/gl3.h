/* gl3.h — GLManager 의 OpenGL 3.3 코어 그리기 (gl3.c · docs/design/gl3.md)
 *   render.c 가 쓰는 SDL 그리기 함수 (SDL_RenderGeometry · SDL_CreateTexture …) 를 같은 이름으로 가로챔:
 *   GR_ON 이면 gl3.c 가 GL 3.3 코어로 그리고 · 아니면 SDL 그대로 (gr_* 가 진짜 SDL 함수를 부름)
 *   GL 3.3 코어 = Windows · 리눅스 · 맥 (코어 4.1) 이 같은 셰이더 (GLSL 330) — HTML (WebGL2 · GLSL ES 300) 과도 거의 같음 */
#ifndef JB_GL3_H
#define JB_GL3_H
#ifndef JB_WASM
#include <SDL.h>

extern int GR_ON;   /* 1 = 이 창은 gl3.c 가 그림 */
/* 창 열기: 성공하면 창을 돌려주고 *ren 에 가짜 그리기 (gl3 의 것) · 안 되면 NULL (창도 지움 · 이유는 rt_sys) */
SDL_Window *gl3_open(const char *title, int w, int h, Uint32 flags, SDL_Renderer **ren);
/* 3D (GLManager): 꼭짓점 = { float x, y, z; Uint8 c[4]; float u, v; } (24 바이트 · render.c 의 GLV) */
void gl3_draw3_begin(const void *vb, int n, int w, int h, float pj0, float pj1);
void gl3_draw3_batch(SDL_Texture *t, int first, int count, int clearDepth, int depthWrite);
void gl3_draw3_end(void);
const char *gl3_info(void);
/* (2단계) 메쉬를 GPU 에 한 번만: 꼭짓점 = 11 float { 모델 위치 3 · 면 법선 3 · 꼭짓점 법선 3 · UV 2 } (삼각형마다 셋) */
unsigned gl3_mesh_new(const float *data, int nverts);
void gl3_mesh_del(unsigned id);
typedef struct {   /* 오브젝트 · 부분 하나 — render.c 의 CPU 빛 계산과 같은 값 */
    float rs[9], nm[9], pos[3];   /* 세계 = rs · 모델 + pos (열 우선) · nm = 법선 (회전 · 크기의 역) */
    float col[3], glow[3], al;    /* 바탕색 (0 ~ 255) · 발광 (255 × 세기 × 색) · 투명도 (0 ~ 1) */
    float pc[3]; int smooth, skip, mirror;   /* pc = 부분 가운데 (점광원을 잼 · 평평) · skip = 빼는 광원 (자기 자신 · -1) · mirror = 앞뒤가 뒤집힘 */
    float uv0[4], uv1[4];         /* faceTex 의 uvm: (x, y, w, h) · (뒤집기 u, v, 나눔 u, v) */
} Gl3Draw;
typedef struct { float eye[3], r[3], u[3], f[3], foc, amb, light[3]; int nl; float lp[16][3], lc[16][3]; } Gl3Cam;
void gl3_mesh_draw(unsigned id, int first, int count, SDL_Texture *t, const Gl3Cam *c, const Gl3Draw *d);   /* "OpenGL 3.3 … · 그래픽 카드" */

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
#endif
#endif
#endif
