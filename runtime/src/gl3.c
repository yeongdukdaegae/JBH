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
typedef struct GrTex { unsigned magic; GLuint id, fbo; int w, h; Uint8 r, g, b, a; SDL_BlendMode blend; } GrTex;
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
static const char *VS3 =   /* 3D: render.c 가 투영한 화면 좌표 + 깊이 (cz) — 예전 GLManager 와 같은 식 (원근 보정 · 깊이 버퍼) */
    "#version 330 core\nlayout(location = 0) in vec3 aP; layout(location = 1) in vec4 aC; layout(location = 2) in vec2 aT;\n"
    "uniform vec2 uVp; uniform vec4 uPj; uniform float uFl; out vec4 vC; out vec2 vT;\n"
    "void main() { float z = aP.z; gl_Position = vec4((aP.x * uPj.z / uVp.x * 2.0 - 1.0) * z, (1.0 - aP.y * uPj.w / uVp.y * 2.0) * z * uFl, z * uPj.x + uPj.y, z); vC = aC; vT = aT; }\n";
static const char *FS3 =
    "#version 330 core\nin vec4 vC; in vec2 vT; uniform sampler2D uS; uniform int uTex; out vec4 oC;\n"
    "void main() { vec4 c = vC; if (uTex == 1) c *= texture(uS, vT); if (c.a < 0.004) discard; oC = c; }\n";
static const char *VSM =   /* (2단계) 메쉬: 변환 · 투영 · 빛을 GPU 로 — render.c render3dIn 의 CPU 계산과 같은 식 (크기 → Z → X → Y · 면 빛 · 점광원 · 발광 · 부드러운 음영) */
    "#version 330 core\nlayout(location = 0) in vec3 aP; layout(location = 1) in vec3 aFN; layout(location = 2) in vec3 aVN; layout(location = 3) in vec2 aT;\n"
    "uniform mat3 uRS, uNM; uniform vec3 uPos, uEye, uR, uU, uF; uniform float uFoc, uFl, uAmb, uAl; uniform vec2 uVp; uniform vec4 uPj;\n"
    "uniform vec3 uLight; uniform int uNL, uSkip, uSm; uniform vec3 uLP[16], uLC[16], uPC, uCol, uGlow; uniform vec4 uUV0, uUV1;\n"
    "out vec4 vC; out vec2 vT;\n"
    "vec3 lit(vec3 n, vec3 at) { float l = uAmb + (1.0 - uAmb) * max(0.0, dot(n, uLight)); vec3 c = vec3(l);\n"
    "  for (int i = 0; i < uNL; i++) { if (i == uSkip) continue; vec3 d = uLP[i] - at; float dd = dot(d, d), dl = sqrt(dd);\n"
    "    float f = dl < 1e-9 ? 1.0 : max(0.0, dot(n, d) / dl); c += f / (1.0 + dd / 16.0) * uLC[i]; }\n"
    "  return c; }\n"
    "void main() {\n"
    "  vec3 W = uRS * aP + uPos, d = W - uEye, c = vec3(dot(d, uR), dot(d, uU), dot(d, uF));\n"
    "  gl_Position = vec4(2.0 * uFoc * c.x / uVp.x, 2.0 * uFoc * c.y / uVp.y * uFl, c.z * uPj.x + uPj.y, c.z);\n"
    "  vec3 n = normalize(uNM * aFN), l;\n"
    "  if (uSm == 1) { vec3 vn = normalize(uNM * aVN); if (dot(vn, n) < 0.0) vn = -vn; l = lit(vn, W); } else l = lit(n, uPC);\n"
    "  vC = vec4(min(vec3(255.0), uCol * l + uGlow) / 255.0, uAl);\n"
    "  vec2 t = aT; if (uUV1.x != 0.0) t.x = 1.0 - t.x; if (uUV1.y != 0.0) t.y = 1.0 - t.y;\n"
    "  vT = vec2((uUV0.x + t.x * uUV0.z) / uUV1.z, (uUV0.y + t.y * uUV0.w) / uUV1.w); }\n";
static GLuint PM; static GLint UM[32];
enum { GM_RS, GM_NM, GM_POS, GM_EYE, GM_R, GM_U, GM_F, GM_FOC, GM_FL, GM_AMB, GM_AL, GM_VP, GM_PJ, GM_LIGHT, GM_NL, GM_SKIP, GM_SM, GM_LP, GM_LC, GM_PC, GM_COL, GM_GLOW, GM_UV0, GM_UV1, GM_TEX };
static const char *UMN[] = {"uRS", "uNM", "uPos", "uEye", "uR", "uU", "uF", "uFoc", "uFl", "uAmb", "uAl", "uVp", "uPj", "uLight", "uNL", "uSkip", "uSm", "uLP", "uLC", "uPC", "uCol", "uGlow", "uUV0", "uUV1", "uTex"};
static GLuint P2, P3, VA2, VA3, VB2, VB3; static GLint U2vp, U2fl, U2tex, U3vp, U3pj, U3fl, U3tex;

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

SDL_Window *gl3_open(const char *title, int w, int h, Uint32 flags, SDL_Renderer **ren) {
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
    if (!(P2 = prog(VS2, FS2)) || !(P3 = prog(VS3, FS3)) || !(PM = prog(VSM, FS3))) goto fail;
    for (int i = 0; i <= GM_TEX; i++) UM[i] = F.GetUniformLocation(PM, UMN[i]);
    U2vp = F.GetUniformLocation(P2, "uVp"); U2fl = F.GetUniformLocation(P2, "uFl"); U2tex = F.GetUniformLocation(P2, "uTex");
    U3vp = F.GetUniformLocation(P3, "uVp"); U3pj = F.GetUniformLocation(P3, "uPj"); U3fl = F.GetUniformLocation(P3, "uFl"); U3tex = F.GetUniformLocation(P3, "uTex");
    F.GenVertexArrays(1, &VA2); F.GenBuffers(1, &VB2); F.BindVertexArray(VA2); F.BindBuffer(GL_ARRAY_BUFFER, VB2);
    F.EnableVertexAttribArray(0); F.EnableVertexAttribArray(1); F.EnableVertexAttribArray(2);
    F.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(SDL_Vertex), (void *)offsetof(SDL_Vertex, position));
    F.VertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(SDL_Vertex), (void *)offsetof(SDL_Vertex, color));
    F.VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(SDL_Vertex), (void *)offsetof(SDL_Vertex, tex_coord));
    F.GenVertexArrays(1, &VA3); F.GenBuffers(1, &VB3); F.BindVertexArray(VA3); F.BindBuffer(GL_ARRAY_BUFFER, VB3);
    F.EnableVertexAttribArray(0); F.EnableVertexAttribArray(1); F.EnableVertexAttribArray(2);
    F.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, (void *)0);
    F.VertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, 24, (void *)12);
    F.VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 24, (void *)16);
    F.PixelStorei(GL_UNPACK_ALIGNMENT, 1); F.PixelStorei(GL_PACK_ALIGNMENT, 1);
    F.Disable(GL_DEPTH_TEST); F.Disable(GL_CULL_FACE);
    SDL_GL_SetSwapInterval(1);   /* SDL_RENDERER_PRESENTVSYNC 와 같음 */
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
    F.UseProgram(P2); F.BindVertexArray(VA2); F.BindBuffer(GL_ARRAY_BUFFER, VB2);
    F.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(SDL_Vertex) * BN, BV, GL_STREAM_DRAW);
    F.Uniform2f(U2vp, (float)w, (float)h); F.Uniform1f(U2fl, TGT ? -1.0f : 1.0f);   /* 판: 위아래를 뒤집어 텍스처의 첫 줄 = 위 */
    F.Uniform1i(U2tex, BT ? 1 : 0);
    F.ActiveTexture(GL_TEXTURE0); F.BindTexture(GL_TEXTURE_2D, BT ? BT->id : 0);
    blendSet(BB); F.Disable(GL_DEPTH_TEST);
    F.DrawArrays(GL_TRIANGLES, 0, BN);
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
    memset(info, 0, sizeof *info); info->name = "opengl3"; info->flags = SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE; return 0;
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
    F.BindTexture(GL_TEXTURE_2D, g->id); F.PixelStorei(GL_UNPACK_ROW_LENGTH, pitch / 4);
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

/* ---------- 3D (render.c 의 glDraw3 이 부름) ---------- */
static int D3W, D3H; static float D3PJ[2];
void gl3_draw3_begin(const void *vb, int n, int w, int h, float pj0, float pj1) {
    flush();
    int tw, th; target(&tw, &th); (void)tw; (void)th;
    D3W = w; D3H = h; F.Viewport(0, 0, w, h);
    F.UseProgram(P3); F.BindVertexArray(VA3); F.BindBuffer(GL_ARRAY_BUFFER, VB3);
    F.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)24 * n, vb, GL_STREAM_DRAW);
    D3PJ[0] = pj0; D3PJ[1] = pj1;
    F.Uniform2f(U3vp, (float)w, (float)h); F.Uniform4f(U3pj, pj0, pj1, 1, 1); F.Uniform1f(U3fl, TGT ? -1.0f : 1.0f);
    blendSet(SDL_BLENDMODE_BLEND); F.Enable(GL_DEPTH_TEST); F.DepthFunc(GL_LEQUAL);
    F.ActiveTexture(GL_TEXTURE0);
}
void gl3_draw3_batch(SDL_Texture *t, int first, int count, int clearDepth, int depthWrite) {
    GrTex *g = gt(t);
    if (clearDepth) { F.DepthMask(GL_TRUE); F.ClearDepth(1); F.Clear(GL_DEPTH_BUFFER_BIT); }
    F.DepthMask(depthWrite ? GL_TRUE : GL_FALSE);
    F.BindTexture(GL_TEXTURE_2D, g ? g->id : 0); F.Uniform1i(U3tex, g ? 1 : 0);
    F.DrawArrays(GL_TRIANGLES, first, count);
}
void gl3_draw3_end(void) { F.DepthMask(GL_TRUE); F.Disable(GL_DEPTH_TEST); F.Disable(GL_CULL_FACE); }

/* ---------- (2단계) GPU 에 둔 메쉬 ---------- */
typedef struct { GLuint va, vb; int n; } GMesh;
static GMesh *GM; static int NGM;
unsigned gl3_mesh_new(const float *data, int nverts) {
    unsigned id = 0; for (int i = 0; i < NGM; i++) if (!GM[i].va) { id = i + 1; break; }
    if (!id) { GM = jb_realloc(GM, sizeof(GMesh) * (NGM + 1)); memset(&GM[NGM], 0, sizeof(GMesh)); id = ++NGM; }
    GMesh *m = &GM[id - 1]; m->n = nverts;
    F.GenVertexArrays(1, &m->va); F.GenBuffers(1, &m->vb); F.BindVertexArray(m->va); F.BindBuffer(GL_ARRAY_BUFFER, m->vb);
    F.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(float) * 11 * nverts, data, GL_STATIC_DRAW);
    for (int a = 0; a < 4; a++) F.EnableVertexAttribArray(a);
    F.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 44, (void *)0); F.VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 44, (void *)12);
    F.VertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 44, (void *)24); F.VertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 44, (void *)36);
    return id;
}
void gl3_mesh_del(unsigned id) {
    if (!id || (int)id > NGM || !GM[id - 1].va) return;
    GMesh *m = &GM[id - 1]; F.DeleteBuffers(1, &m->vb); F.DeleteVertexArrays(1, &m->va); m->va = m->vb = 0;
}
void gl3_mesh_draw(unsigned id, int first, int count, SDL_Texture *t, const Gl3Cam *c, const Gl3Draw *d) {   /* gl3_draw3_begin 과 _end 사이 */
    if (!id || (int)id > NGM || !GM[id - 1].va || count <= 0) return;
    GrTex *g = gt(t);
    F.UseProgram(PM); F.BindVertexArray(GM[id - 1].va);
    F.UniformMatrix3fv(UM[GM_RS], 1, GL_FALSE, d->rs); F.UniformMatrix3fv(UM[GM_NM], 1, GL_FALSE, d->nm); F.Uniform3fv(UM[GM_POS], 1, d->pos);
    F.Uniform3fv(UM[GM_EYE], 1, c->eye); F.Uniform3fv(UM[GM_R], 1, c->r); F.Uniform3fv(UM[GM_U], 1, c->u); F.Uniform3fv(UM[GM_F], 1, c->f);
    F.Uniform1f(UM[GM_FOC], c->foc); F.Uniform1f(UM[GM_FL], TGT ? -1.0f : 1.0f); F.Uniform1f(UM[GM_AMB], c->amb); F.Uniform3fv(UM[GM_LIGHT], 1, c->light);
    F.Uniform2f(UM[GM_VP], (float)D3W, (float)D3H); F.Uniform4f(UM[GM_PJ], D3PJ[0], D3PJ[1], 1, 1);
    F.Uniform1i(UM[GM_NL], c->nl); if (c->nl) { F.Uniform3fv(UM[GM_LP], c->nl, &c->lp[0][0]); F.Uniform3fv(UM[GM_LC], c->nl, &c->lc[0][0]); }
    F.Uniform1i(UM[GM_SKIP], d->skip); F.Uniform1i(UM[GM_SM], d->smooth); F.Uniform3fv(UM[GM_PC], 1, d->pc);
    F.Uniform3fv(UM[GM_COL], 1, d->col); F.Uniform3fv(UM[GM_GLOW], 1, d->glow); F.Uniform1f(UM[GM_AL], d->al);
    F.Uniform4f(UM[GM_UV0], d->uv0[0], d->uv0[1], d->uv0[2], d->uv0[3]); F.Uniform4f(UM[GM_UV1], d->uv1[0], d->uv1[1], d->uv1[2], d->uv1[3]);
    F.Uniform1i(UM[GM_TEX], g ? 1 : 0); F.BindTexture(GL_TEXTURE_2D, g ? g->id : 0);
    F.Enable(GL_CULL_FACE); F.CullFace(GL_BACK);   /* 뒷면 = render.c 의 dot(법선, 눈 쪽) <= 0 */
    F.FrontFace(((d->mirror != 0) ^ (TGT != NULL)) ? GL_CW : GL_CCW);
    F.DepthMask(GL_TRUE);
    F.DrawArrays(GL_TRIANGLES, first, count);
    F.Disable(GL_CULL_FACE);
    F.UseProgram(P3); F.BindVertexArray(VA3);   /* 다음 묶음 (CPU 삼각형) 을 위해 */
}
#endif
