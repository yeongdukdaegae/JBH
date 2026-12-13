/* gl3.c — GLManager 의 OpenGL 3.3 코어 그리기 (docs/design/gl3.md)
 *   glm.setGL(); 인 프로젝트는 창을 GL 3.3 코어 문맥으로 열고, render.c 의 SDL 그리기 (2D · 글자 · 그림 · 판 · 화면 읽기) 와
 *   3D 삼각형을 모두 여기서 그림 — wasm_sdl.c (HTML 의 WebGL) 처럼 모든 그리기를 삼각형으로 모아 한 번에 보냄
 *   GL 3.3 코어가 안 되면 gl3_open 이 NULL → render.c 가 예전 길 (SDL 그리기 + 호환 GL · 안 되면 CPU)
 *   셰이더 = GLSL 330 core — 맥 (코어 4.1 · forward compatible) 도 같음 */
#ifndef JB_WASM
#define GL3_IMPL
#include "rt.h"
#include "gl3.h"
#include <SDL_opengl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

int GR_ON;
#define GR_MAGIC 0x47523354u   /* 'GR3T' — 이 텍스처가 gl3 의 것인지 */
typedef struct GrTex { unsigned magic; GLuint id, fbo; int w, h; Uint8 r, g, b, a; SDL_BlendMode blend; void *ud; } GrTex;
static struct { int dummy; } GREN;   /* 가짜 SDL_Renderer (주소만 씀) */
static SDL_Window *GW; static SDL_GLContext GCX;
static Uint8 DC[4] = {0, 0, 0, 255}; static SDL_BlendMode DBLEND = SDL_BLENDMODE_NONE;
static float SX = 1, SY = 1;
static GrTex *TGT;   /* 지금 그리는 판 (NULL = 창) */
static char INFO[256];

static struct {
    const GLubyte *(APIENTRY *GetString)(GLenum); void (APIENTRY *GetIntegerv)(GLenum, GLint *);
    void (APIENTRY *Enable)(GLenum); void (APIENTRY *Disable)(GLenum); void (APIENTRY *Clear)(GLbitfield); void (APIENTRY *ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
    void (APIENTRY *ClearDepth)(GLdouble); void (APIENTRY *DepthMask)(GLboolean); void (APIENTRY *DepthFunc)(GLenum); void (APIENTRY *Viewport)(GLint, GLint, GLsizei, GLsizei);
    void (APIENTRY *DrawArrays)(GLenum, GLint, GLsizei); void (APIENTRY *GenTextures)(GLsizei, GLuint *); void (APIENTRY *DeleteTextures)(GLsizei, const GLuint *);
    void (APIENTRY *BindTexture)(GLenum, GLuint); void (APIENTRY *TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
    void (APIENTRY *TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *); void (APIENTRY *TexParameteri)(GLenum, GLenum, GLint);
    void (APIENTRY *PixelStorei)(GLenum, GLint); void (APIENTRY *ReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
    PFNGLBLENDFUNCSEPARATEPROC BlendFuncSeparate; PFNGLACTIVETEXTUREPROC ActiveTexture;
    PFNGLCREATESHADERPROC CreateShader; PFNGLSHADERSOURCEPROC ShaderSource; PFNGLCOMPILESHADERPROC CompileShader; PFNGLGETSHADERIVPROC GetShaderiv; PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog;
    PFNGLCREATEPROGRAMPROC CreateProgram; PFNGLATTACHSHADERPROC AttachShader; PFNGLBINDATTRIBLOCATIONPROC BindAttribLocation; PFNGLLINKPROGRAMPROC LinkProgram; PFNGLGETPROGRAMIVPROC GetProgramiv;
    PFNGLUSEPROGRAMPROC UseProgram; PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation; PFNGLUNIFORM1IPROC Uniform1i; PFNGLUNIFORM1FPROC Uniform1f; PFNGLUNIFORM2FPROC Uniform2f; PFNGLUNIFORM4FPROC Uniform4f; PFNGLUNIFORM3FPROC Uniform3f; PFNGLUNIFORM3FVPROC Uniform3fv; PFNGLUNIFORMMATRIX3FVPROC UniformMatrix3fv; PFNGLDELETEBUFFERSPROC DeleteBuffers; PFNGLDELETEVERTEXARRAYSPROC DeleteVertexArrays; void (APIENTRY *CullFace)(GLenum); void (APIENTRY *FrontFace)(GLenum);
    PFNGLGENBUFFERSPROC GenBuffers; PFNGLBINDBUFFERPROC BindBuffer; PFNGLBUFFERDATAPROC BufferData;
    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray; PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer;
    PFNGLGENVERTEXARRAYSPROC GenVertexArrays; PFNGLBINDVERTEXARRAYPROC BindVertexArray;
    PFNGLGENFRAMEBUFFERSPROC GenFramebuffers; PFNGLBINDFRAMEBUFFERPROC BindFramebuffer; PFNGLFRAMEBUFFERTEXTURE2DPROC FramebufferTexture2D;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC CheckFramebufferStatus; PFNGLDELETEFRAMEBUFFERSPROC DeleteFramebuffers;
} F;

/* ---------- 셰이더 ---------- */
static const char *VS2 =   /* 2D: 픽셀 좌표 → 화면 (uFl = 판에 그릴 때 위아래를 그대로 · 텍스처의 첫 줄 = 위) */
    "#version 330 core\nlayout(location = 0) in vec2 aP; layout(location = 1) in vec4 aC; layout(location = 2) in vec2 aT;\n"
    "uniform vec2 uVp; uniform float uFl; out vec4 vC; out vec2 vT;\n"
    "void main() { gl_Position = vec4(aP.x / uVp.x * 2.0 - 1.0, (1.0 - aP.y / uVp.y * 2.0) * uFl, 0.0, 1.0); vC = aC; vT = aT; }\n";
static const char *FS2 =
    "#version 330 core\nin vec4 vC; in vec2 vT; uniform sampler2D uS; uniform int uTex; out vec4 oC;\n"
    "void main() { vec4 c = vC; if (uTex == 1) c *= texture(uS, vT); oC = c; }\n";
static GLuint P2, VA2, VB2, VAL; static GLint U2vp, U2fl, U2tex;   /* VAL = render.c 의 GLManager 가 쓰는 VAO (코어는 VAO 가 꼭 있어야 함) */

static GLuint sh(GLenum ty, const char *src) {
    GLuint s = F.CreateShader(ty); F.ShaderSource(s, 1, &src, NULL); F.CompileShader(s);
    GLint ok = 0; F.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char lg[512] = ""; F.GetShaderInfoLog(s, sizeof lg, NULL, lg); rt_sys("GLManager: 셰이더 오류 — %s", lg); return 0; }
    return s;
}
static GLuint prog(const char *vs, const char *fs) {
    GLuint v = sh(GL_VERTEX_SHADER, vs), f = v ? sh(GL_FRAGMENT_SHADER, fs) : 0; if (!f) return 0;
    GLuint p = F.CreateProgram(); F.AttachShader(p, v); F.AttachShader(p, f); F.LinkProgram(p);
    GLint ok = 0; F.GetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { rt_sys("GLManager: 셰이더를 잇지 못했습니다"); return 0; }
    F.UseProgram(p); F.Uniform1i(F.GetUniformLocation(p, "uS"), 0);
    return p;
}
static int load(void) {
#define L(n) if (!(*(void **)&F.n = SDL_GL_GetProcAddress("gl" #n))) { rt_sys("GLManager: gl" #n " 이 없습니다"); return 0; }
    L(GetString) L(GetIntegerv) L(Enable) L(Disable) L(Clear) L(ClearColor) L(ClearDepth) L(DepthMask) L(DepthFunc) L(Viewport) L(DrawArrays)
    L(GenTextures) L(DeleteTextures) L(BindTexture) L(TexImage2D) L(TexSubImage2D) L(TexParameteri) L(PixelStorei) L(ReadPixels)
    L(BlendFuncSeparate) L(ActiveTexture) L(CreateShader) L(ShaderSource) L(CompileShader) L(GetShaderiv) L(GetShaderInfoLog)
    L(CreateProgram) L(AttachShader) L(BindAttribLocation) L(LinkProgram) L(GetProgramiv) L(UseProgram) L(GetUniformLocation) L(Uniform1i) L(Uniform1f) L(Uniform2f) L(Uniform4f) L(Uniform3f) L(Uniform3fv) L(UniformMatrix3fv) L(DeleteBuffers) L(DeleteVertexArrays) L(CullFace) L(FrontFace)
    L(GenBuffers) L(BindBuffer) L(BufferData) L(EnableVertexAttribArray) L(VertexAttribPointer) L(GenVertexArrays) L(BindVertexArray)
    L(GenFramebuffers) L(BindFramebuffer) L(FramebufferTexture2D) L(CheckFramebufferStatus) L(DeleteFramebuffers)
#undef L
    return 1;
}

SDL_Window *gl3_open(const char *title, int w, int h, Uint32 flags, int vsync, SDL_Renderer **ren) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24); SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    GW = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags | SDL_WINDOW_OPENGL);
    if (!GW) { rt_sys("GLManager: OpenGL 창을 만들 수 없습니다 (%s)", SDL_GetError()); goto fail; }
    GCX = SDL_GL_CreateContext(GW);
    if (!GCX) { rt_sys("GLManager: OpenGL 3.3 코어를 쓸 수 없습니다 (%s)", SDL_GetError()); goto fail; }
    if (!load()) goto fail;
    {
        const char *ver = (const char *)F.GetString(GL_VERSION); int ma = 0, mi = 0;
        if (!ver || sscanf(ver, "%d.%d", &ma, &mi) != 2 || ma * 10 + mi < 33) { rt_sys("GLManager: OpenGL %s — 3.3 이 아닙니다", ver ? ver : "?"); goto fail; }
        snprintf(INFO, sizeof INFO, "OpenGL %s · %s", ver, (const char *)F.GetString(GL_RENDERER));
    }
    if (!(P2 = prog(VS2, FS2))) goto fail;
    U2vp = F.GetUniformLocation(P2, "uVp"); U2fl = F.GetUniformLocation(P2, "uFl"); U2tex = F.GetUniformLocation(P2, "uTex");
    F.GenVertexArrays(1, &VA2); F.GenBuffers(1, &VB2); F.BindVertexArray(VA2); F.BindBuffer(GL_ARRAY_BUFFER, VB2);
    F.EnableVertexAttribArray(0); F.EnableVertexAttribArray(1); F.EnableVertexAttribArray(2);
    F.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(SDL_Vertex), (void *)offsetof(SDL_Vertex, position));
    F.VertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(SDL_Vertex), (void *)offsetof(SDL_Vertex, color));
    F.VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(SDL_Vertex), (void *)offsetof(SDL_Vertex, tex_coord));
    F.GenVertexArrays(1, &VAL); F.BindVertexArray(VAL);   /* 평소에 묶인 VAO = render.c 의 것 (flush 는 VA2 를 잠깐 묶었다가 되돌림) */
    F.PixelStorei(GL_UNPACK_ALIGNMENT, 1); F.PixelStorei(GL_PACK_ALIGNMENT, 1);
    F.Disable(GL_DEPTH_TEST); F.Disable(GL_CULL_FACE);
    SDL_GL_SetSwapInterval(vsync ? 1 : 0);   /* SDL_RENDERER_PRESENTVSYNC 와 같음 */
    GR_ON = 1; *ren = (SDL_Renderer *)&GREN;
    rt_sys("GLManager: 2D · 3D 를 GPU 로 그립니다 (%s)", INFO);
    return GW;
fail:
    if (GCX) SDL_GL_DeleteContext(GCX);
    if (GW) SDL_DestroyWindow(GW);
    GCX = NULL; GW = NULL; GR_ON = 0;
    SDL_GL_ResetAttributes();
    return NULL;
}
const char *gl3_info(void) { return INFO; }

/* ---------- 모아 그리기 (같은 텍스처 · 같은 섞기가 이어지는 동안) ---------- */
static SDL_Vertex *BV; static int BN, BCAP; static GrTex *BT; static SDL_BlendMode BB = SDL_BLENDMODE_BLEND;
static void blendSet(SDL_BlendMode m) {
    if (m == SDL_BLENDMODE_NONE) { F.Disable(GL_BLEND); return; }
    F.Enable(GL_BLEND);
    if (m == SDL_BLENDMODE_ADD) F.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
    else if (m == SDL_BLENDMODE_MOD) F.BlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    else F.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);   /* SDL 의 BLEND 와 같음 */
}
static void target(int *w, int *h) {   /* 지금 판의 크기 · 판 묶기 */
    if (TGT) { F.BindFramebuffer(GL_FRAMEBUFFER, TGT->fbo); *w = TGT->w; *h = TGT->h; }
    else { F.BindFramebuffer(GL_FRAMEBUFFER, 0); SDL_GL_GetDrawableSize(GW, w, h); }
    F.Viewport(0, 0, *w, *h);
}
static void flush(void) {
    if (!BN) return;
    int w, h; target(&w, &h);
    GLint pva = 0; F.GetIntegerv(GL_VERTEX_ARRAY_BINDING, &pva);
    F.UseProgram(P2); F.BindVertexArray(VA2); F.BindBuffer(GL_ARRAY_BUFFER, VB2);
    F.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(SDL_Vertex) * BN, BV, GL_STREAM_DRAW);
    F.Disable(GL_CULL_FACE); F.Disable(GL_POLYGON_OFFSET_FILL); F.Disable(GL_SCISSOR_TEST);   /* GLManager 가 켜 둔 것 */
    F.Uniform2f(U2vp, (float)w, (float)h); F.Uniform1f(U2fl, TGT ? -1.0f : 1.0f);   /* 판: 위아래를 뒤집어 텍스처의 첫 줄 = 위 */
    F.Uniform1i(U2tex, BT ? 1 : 0);
    F.ActiveTexture(GL_TEXTURE0); F.BindTexture(GL_TEXTURE_2D, BT ? BT->id : 0);
    blendSet(BB); F.Disable(GL_DEPTH_TEST);
    F.DrawArrays(GL_TRIANGLES, 0, BN);
    F.BindVertexArray((GLuint)pva);
    BN = 0;
}
static void push(GrTex *t, SDL_BlendMode m, const SDL_Vertex *v, int nv, const int *idx, int ni) {
    if (BN && (t != BT || m != BB)) flush();
    BT = t; BB = m;
    int n = idx ? ni : nv;
    if (BN + n > BCAP) { BCAP = (BN + n) * 2 + 4096; BV = jb_realloc(BV, sizeof(SDL_Vertex) * BCAP); }
    Uint8 mr = t ? t->r : 255, mg = t ? t->g : 255, mb = t ? t->b : 255, ma = t ? t->a : 255;
    for (int i = 0; i < n; i++) {
        int k = idx ? idx[i] : i; if (k < 0 || k >= nv) continue;
        SDL_Vertex o = v[k];
        o.position.x *= SX; o.position.y *= SY;
        if (mr != 255 || mg != 255 || mb != 255 || ma != 255) { o.color.r = (Uint8)(o.color.r * mr / 255); o.color.g = (Uint8)(o.color.g * mg / 255); o.color.b = (Uint8)(o.color.b * mb / 255); o.color.a = (Uint8)(o.color.a * ma / 255); }
        BV[BN++] = o;
    }
}
static void quad(GrTex *t, SDL_BlendMode m, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, SDL_Color c) {
    SDL_Vertex q[4] = {{{x0, y0}, c, {u0, v0}}, {{x1, y0}, c, {u1, v0}}, {{x1, y1}, c, {u1, v1}}, {{x0, y1}, c, {u0, v1}}};
    static const int idx[6] = {0, 1, 2, 0, 2, 3};
    push(t, m, q, 4, idx, 6);
}
static SDL_Color dcol(void) { SDL_Color c = {DC[0], DC[1], DC[2], DC[3]}; return c; }
static GrTex *gt(SDL_Texture *t) { GrTex *g = (GrTex *)t; return g && g->magic == GR_MAGIC ? g : NULL; }

/* ---------- SDL 이름 (GR_ON 이 아니면 진짜 SDL) ---------- */
int gr_SetRenderDrawColor(SDL_Renderer *r, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) { if (!GR_ON) return SDL_SetRenderDrawColor(r, cr, cg, cb, ca); DC[0] = cr; DC[1] = cg; DC[2] = cb; DC[3] = ca; return 0; }
int gr_SetRenderDrawBlendMode(SDL_Renderer *r, SDL_BlendMode m) { if (!GR_ON) return SDL_SetRenderDrawBlendMode(r, m); DBLEND = m; return 0; }
int gr_RenderClear(SDL_Renderer *r) {
    if (!GR_ON) return SDL_RenderClear(r);
    flush(); int w, h; target(&w, &h);
    F.ClearColor(DC[0] / 255.0f, DC[1] / 255.0f, DC[2] / 255.0f, DC[3] / 255.0f); F.DepthMask(GL_TRUE); F.ClearDepth(1); F.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    return 0;
}
void gr_RenderPresent(SDL_Renderer *r) { if (!GR_ON) { SDL_RenderPresent(r); return; } flush(); SDL_GL_SwapWindow(GW); }
int gr_RenderFlush(SDL_Renderer *r) { if (!GR_ON) return SDL_RenderFlush(r); flush(); return 0; }
int gr_RenderDrawLinesF(SDL_Renderer *r, const SDL_FPoint *p, int n) {
    if (!GR_ON) return SDL_RenderDrawLinesF(r, p, n);
    SDL_Color c = dcol();
    for (int i = 0; i + 1 < n; i++) {   /* 1 픽셀 선 = 가는 사각형 (wasm_sdl.c 와 같음) */
        float dx = p[i + 1].x - p[i].x, dy = p[i + 1].y - p[i].y, L = dx * dx + dy * dy; if (L <= 0) continue;
        float s = 1.0f / SDL_sqrtf(L) * 0.5f, nx = -dy * s, ny = dx * s;
        SDL_Vertex v[4] = {{{p[i].x + nx, p[i].y + ny}, c, {0, 0}}, {{p[i + 1].x + nx, p[i + 1].y + ny}, c, {0, 0}}, {{p[i + 1].x - nx, p[i + 1].y - ny}, c, {0, 0}}, {{p[i].x - nx, p[i].y - ny}, c, {0, 0}}};
        static const int idx[6] = {0, 1, 2, 0, 2, 3};
        push(NULL, DBLEND, v, 4, idx, 6);
    }
    return 0;
}
int gr_RenderFillRectF(SDL_Renderer *r, const SDL_FRect *rc) {
    if (!GR_ON) return SDL_RenderFillRectF(r, rc);
    quad(NULL, DBLEND, rc->x, rc->y, rc->x + rc->w, rc->y + rc->h, 0, 0, 0, 0, dcol()); return 0;
}
int gr_RenderDrawRectF(SDL_Renderer *r, const SDL_FRect *rc) {
    if (!GR_ON) return SDL_RenderDrawRectF(r, rc);
    SDL_Color c = dcol(); float x0 = rc->x, y0 = rc->y, x1 = rc->x + rc->w, y1 = rc->y + rc->h;
    quad(NULL, DBLEND, x0, y0, x1, y0 + 1, 0, 0, 0, 0, c); quad(NULL, DBLEND, x0, y1 - 1, x1, y1, 0, 0, 0, 0, c);
    quad(NULL, DBLEND, x0, y0 + 1, x0 + 1, y1 - 1, 0, 0, 0, 0, c); quad(NULL, DBLEND, x1 - 1, y0 + 1, x1, y1 - 1, 0, 0, 0, 0, c);
    return 0;
}
int gr_RenderGeometry(SDL_Renderer *r, SDL_Texture *t, const SDL_Vertex *v, int nv, const int *idx, int ni) {
    if (!GR_ON) return SDL_RenderGeometry(r, t, v, nv, idx, ni);
    GrTex *g = gt(t); push(g, g ? g->blend : DBLEND, v, nv, idx, ni); return 0;
}
int gr_RenderCopyF(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *src, const SDL_FRect *dst) {
    if (!GR_ON) return SDL_RenderCopyF(r, t, src, dst);
    GrTex *g = gt(t); if (!g) return -1;
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    if (src) { u0 = (float)src->x / g->w; v0 = (float)src->y / g->h; u1 = (float)(src->x + src->w) / g->w; v1 = (float)(src->y + src->h) / g->h; }
    float x0 = 0, y0 = 0, x1, y1;
    if (dst) { x0 = dst->x; y0 = dst->y; x1 = dst->x + dst->w; y1 = dst->y + dst->h; }
    else { int w, h; gr_GetRendererOutputSize(r, &w, &h); x1 = (float)w / SX; y1 = (float)h / SY; }
    SDL_Color c = {255, 255, 255, 255};
    quad(g, g->blend, x0, y0, x1, y1, u0, v0, u1, v1, c); return 0;
}
int gr_RenderCopy(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *src, const SDL_Rect *dst) {
    if (!GR_ON) return SDL_RenderCopy(r, t, src, dst);
    if (!dst) return gr_RenderCopyF(r, t, src, NULL);
    SDL_FRect d = {(float)dst->x, (float)dst->y, (float)dst->w, (float)dst->h}; return gr_RenderCopyF(r, t, src, &d);
}
int gr_RenderSetScale(SDL_Renderer *r, float sx, float sy) { if (!GR_ON) return SDL_RenderSetScale(r, sx, sy); SX = sx; SY = sy; return 0; }
int gr_GetRendererOutputSize(SDL_Renderer *r, int *w, int *h) {
    if (!GR_ON) return SDL_GetRendererOutputSize(r, w, h);
    int a, b; if (TGT) { a = TGT->w; b = TGT->h; } else SDL_GL_GetDrawableSize(GW, &a, &b);
    if (w) *w = a; if (h) *h = b; return 0;
}
int gr_GetRendererInfo(SDL_Renderer *r, SDL_RendererInfo *info) {
    if (!GR_ON) return SDL_GetRendererInfo(r, info);
    memset(info, 0, sizeof *info); info->name = "opengl";   /* render.c 의 glInit 이 GL 문맥인지 보는 이름 */ info->flags = SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE; return 0;
}
int gr_RenderReadPixels(SDL_Renderer *r, const SDL_Rect *rc, Uint32 fmt, void *px, int pitch) {
    if (!GR_ON) return SDL_RenderReadPixels(r, rc, fmt, px, pitch);
    if (fmt != SDL_PIXELFORMAT_ABGR8888) return -1;
    flush(); int w, h; target(&w, &h);
    int x = rc ? rc->x : 0, y = rc ? rc->y : 0, rw = rc ? rc->w : w, rh = rc ? rc->h : h;
    unsigned char *tmp = malloc((size_t)rw * rh * 4); if (!tmp) return -1;
    F.ReadPixels(x, TGT ? y : h - y - rh, rw, rh, GL_RGBA, GL_UNSIGNED_BYTE, tmp);
    for (int j = 0; j < rh; j++) memcpy((unsigned char *)px + (size_t)j * pitch, tmp + (size_t)(TGT ? j : rh - 1 - j) * rw * 4, (size_t)rw * 4);   /* 창은 아래부터 · 판은 위부터 (uFl) */
    free(tmp); return 0;
}
SDL_bool gr_RenderTargetSupported(SDL_Renderer *r) { if (!GR_ON) return SDL_RenderTargetSupported(r); return SDL_TRUE; }
int gr_SetRenderTarget(SDL_Renderer *r, SDL_Texture *t) {
    if (!GR_ON) return SDL_SetRenderTarget(r, t);
    GrTex *g = gt(t); if (t && (!g || !g->fbo)) return -1;
    flush(); TGT = g; return 0;
}
SDL_Texture *gr_GetRenderTarget(SDL_Renderer *r) { if (!GR_ON) return SDL_GetRenderTarget(r); return (SDL_Texture *)TGT; }
void gr_DestroyRenderer(SDL_Renderer *r) {
    if (!GR_ON) { SDL_DestroyRenderer(r); return; }
    flush(); BN = 0; BT = NULL; TGT = NULL;
    if (GCX) SDL_GL_DeleteContext(GCX);
    GCX = NULL; GR_ON = 0;
}
SDL_Texture *gr_CreateTexture(SDL_Renderer *r, Uint32 fmt, int acc, int w, int h) {
    if (!GR_ON) return SDL_CreateTexture(r, fmt, acc, w, h);
    if (w <= 0 || h <= 0) return NULL;
    GrTex *g = calloc(1, sizeof *g); if (!g) return NULL;
    g->magic = GR_MAGIC; g->w = w; g->h = h; g->r = g->g = g->b = g->a = 255; g->blend = SDL_BLENDMODE_NONE;   /* SDL 의 기본 섞기 = NONE */
    F.GenTextures(1, &g->id); F.BindTexture(GL_TEXTURE_2D, g->id);
    F.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    F.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); F.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);   /* SDL 기본 = 가장 가까운 픽셀 */
    F.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); F.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (acc == SDL_TEXTUREACCESS_TARGET) {
        F.GenFramebuffers(1, &g->fbo); F.BindFramebuffer(GL_FRAMEBUFFER, g->fbo);
        F.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g->id, 0);
        if (F.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { F.DeleteFramebuffers(1, &g->fbo); g->fbo = 0; }
        F.BindFramebuffer(GL_FRAMEBUFFER, TGT ? TGT->fbo : 0);
        if (!g->fbo) { F.DeleteTextures(1, &g->id); free(g); return NULL; }
    }
    (void)fmt;   /* ABGR8888 (= RGBA 바이트) 만 씀 · 판 (TARGET) 은 읽지 않으므로 ARGB 도 같게 */
    return (SDL_Texture *)g;
}
int gr_UpdateTexture(SDL_Texture *t, const SDL_Rect *rc, const void *px, int pitch) {
    if (!GR_ON) return SDL_UpdateTexture(t, rc, px, pitch);
    GrTex *g = gt(t); if (!g) return -1;
    if (BN && BT == g) flush();   /* 모아 둔 것이 이 텍스처를 쓰면 먼저 그림 */
    int x = rc ? rc->x : 0, y = rc ? rc->y : 0, w = rc ? rc->w : g->w, h = rc ? rc->h : g->h;
    F.BindTexture(GL_TEXTURE_2D, g->id); F.PixelStorei(GL_UNPACK_ALIGNMENT, 1); F.PixelStorei(GL_UNPACK_ROW_LENGTH, pitch / 4);
    F.TexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    F.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    return 0;
}
void gr_DestroyTexture(SDL_Texture *t) {
    if (!GR_ON) { SDL_DestroyTexture(t); return; }
    GrTex *g = gt(t); if (!g) return;
    if (BN && BT == g) flush();
    if (TGT == g) { flush(); TGT = NULL; }
    if (g->fbo) F.DeleteFramebuffers(1, &g->fbo);
    F.DeleteTextures(1, &g->id); g->magic = 0; free(g);
}
int gr_SetTextureScaleMode(SDL_Texture *t, SDL_ScaleMode m) {
    if (!GR_ON) return SDL_SetTextureScaleMode(t, m);
    GrTex *g = gt(t); if (!g) return -1;
    if (BN && BT == g) flush();
    GLint f = m == SDL_ScaleModeNearest ? GL_NEAREST : GL_LINEAR;
    F.BindTexture(GL_TEXTURE_2D, g->id); F.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); F.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    return 0;
}
int gr_SetTextureColorMod(SDL_Texture *t, Uint8 r, Uint8 g_, Uint8 b) { if (!GR_ON) return SDL_SetTextureColorMod(t, r, g_, b); GrTex *g = gt(t); if (!g) return -1; g->r = r; g->g = g_; g->b = b; return 0; }
int gr_SetTextureAlphaMod(SDL_Texture *t, Uint8 a) { if (!GR_ON) return SDL_SetTextureAlphaMod(t, a); GrTex *g = gt(t); if (!g) return -1; g->a = a; return 0; }
int gr_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode m) { if (!GR_ON) return SDL_SetTextureBlendMode(t, m); GrTex *g = gt(t); if (!g) return -1; if (BN && BT == g) flush(); g->blend = m; return 0; }

/* ---------- render.c 의 GLManager (0.10.1 의 GPU 길 · GLSL 120) 를 코어 문맥에서 ---------- */
/* GLSL 120 → 330 core: attribute → in · varying → out (꼭짓점) / in (조각) · texture2D → texture · gl_FragColor → oC */
static char *repl(const char *s, const char *a, const char *b) {   /* 낱말 a 를 모두 b 로 (앞뒤가 이름 글자가 아닐 때만) */
    size_t la = strlen(a), lb = strlen(b), n = 0, cap = strlen(s) * 2 + 64; char *o = malloc(cap); if (!o) return NULL;
    for (const char *q = s; *q; ) {
        int hit = !strncmp(q, a, la) && (q == s || !(SDL_isalnum((unsigned char)q[-1]) || q[-1] == '_')) && !(SDL_isalnum((unsigned char)q[la]) || q[la] == '_');
        if (n + lb + 2 > cap) { cap = cap * 2 + lb; char *t = realloc(o, cap); if (!t) { free(o); return NULL; } o = t; }
        if (hit) { memcpy(o + n, b, lb); n += lb; q += la; } else o[n++] = *q++;
    }
    o[n] = 0; return o;
}
char *gl3_glsl(const char *src, int frag) {
    char *s = repl(src, "#version 120", "#version 330 core"), *t;
    #define R(a_, b_) do { t = s ? repl(s, a_, b_) : NULL; free(s); s = t; } while (0)
    R("attribute", "in"); R("varying", frag ? "in" : "out"); R("texture2D", "texture");
    if (frag) {
        R("gl_FragColor", "oC");
        if (s) { char *v = strstr(s, "#version 330 core\n"); if (v) { size_t k = (size_t)(v - s) + 18, L = strlen(s); char *o = malloc(L + 32); if (o) { memcpy(o, s, k); memcpy(o + k, "out vec4 oC;\n", 13); memcpy(o + k + 13, s + k, L - k + 1); } free(s); s = o; } }
    }
    #undef R
    return s;
}
/* SDL_GL_BindTexture · 텍스처 사용자 데이터 (밉맵 상태) — 이 문맥의 텍스처는 GrTex */
int gr_GL_BindTexture(SDL_Texture *t, float *tw, float *th) {
    if (!GR_ON) return SDL_GL_BindTexture(t, tw, th);
    GrTex *g = gt(t); if (!g) return -1;
    if (BN && BT == g) flush();
    F.BindTexture(GL_TEXTURE_2D, g->id); if (tw) *tw = 1; if (th) *th = 1; return 0;
}
int gr_GL_UnbindTexture(SDL_Texture *t) { if (!GR_ON) return SDL_GL_UnbindTexture(t); (void)t; F.BindTexture(GL_TEXTURE_2D, 0); return 0; }
int gr_SetTextureUserData(SDL_Texture *t, void *ud) { if (!GR_ON) return SDL_SetTextureUserData(t, ud); GrTex *g = gt(t); if (!g) return -1; g->ud = ud; return 0; }
void *gr_GetTextureUserData(SDL_Texture *t) { if (!GR_ON) return SDL_GetTextureUserData(t); GrTex *g = gt(t); return g ? g->ud : NULL; }
#endif
