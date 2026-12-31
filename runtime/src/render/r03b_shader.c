/* r03b_shader.c — GL 셰이더 만들기 (glInit)
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include <SDL_opengl.h>

static struct {
    const GLubyte *(APIENTRY *GetString)(GLenum);
    void(APIENTRY *GetIntegerv)(GLenum, GLint *);
    GLboolean(APIENTRY *IsEnabled)(GLenum);
    void(APIENTRY *Enable)(GLenum);
    void(APIENTRY *Disable)(GLenum);
    void(APIENTRY *PolygonOffset)(GLfloat, GLfloat);
    void(APIENTRY *DepthMask)(GLboolean);
    void(APIENTRY *DepthFunc)(GLenum);
    void(APIENTRY *Clear)(GLbitfield);
    void(APIENTRY *ClearDepth)(GLdouble);
    void(APIENTRY *Viewport)(GLint, GLint, GLsizei, GLsizei);
    void(APIENTRY *DrawArrays)(GLenum, GLint, GLsizei);
    void(APIENTRY *EnableClientState)(GLenum);
    void(APIENTRY *BindTexture)(GLenum, GLuint);
    void(APIENTRY *DisableClientState)(GLenum);
    void(APIENTRY *TexParameteri)(GLenum, GLenum, GLint);
    void(APIENTRY *TexParameterf)(GLenum, GLenum, GLfloat);
    PFNGLGENERATEMIPMAPPROC GenerateMipmap;
    void(APIENTRY *Finish)(void);
    void(APIENTRY *Scissor)(GLint, GLint, GLsizei, GLsizei);
    void(APIENTRY *TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
    void(APIENTRY *TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
    void(APIENTRY *PixelStorei)(GLenum, GLint);
    void(APIENTRY *GenTextures)(GLsizei, GLuint *);
    PFNGLBLENDFUNCSEPARATEPROC BlendFuncSeparate;
    PFNGLACTIVETEXTUREPROC ActiveTexture;
    PFNGLCREATESHADERPROC CreateShader;
    PFNGLSHADERSOURCEPROC ShaderSource;
    PFNGLCOMPILESHADERPROC CompileShader;
    PFNGLGETSHADERIVPROC GetShaderiv;
    PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog;
    PFNGLCREATEPROGRAMPROC CreateProgram;
    PFNGLATTACHSHADERPROC AttachShader;
    PFNGLBINDATTRIBLOCATIONPROC BindAttribLocation;
    PFNGLLINKPROGRAMPROC LinkProgram;
    PFNGLGETPROGRAMIVPROC GetProgramiv;
    PFNGLUSEPROGRAMPROC UseProgram;
    PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation;
    PFNGLUNIFORM1IPROC Uniform1i;
    PFNGLUNIFORM2FPROC Uniform2f;
    PFNGLUNIFORM3FPROC Uniform3f;
    PFNGLUNIFORM3FVPROC Uniform3fv;
    PFNGLUNIFORM4FVPROC Uniform4fv;
    PFNGLUNIFORM4FPROC Uniform4f;
    PFNGLGENBUFFERSPROC GenBuffers;
    PFNGLBINDBUFFERPROC BindBuffer;
    PFNGLBUFFERDATAPROC BufferData;
    PFNGLDELETEBUFFERSPROC DeleteBuffers;
    PFNGLUNIFORM1FPROC Uniform1f;
    PFNGLUNIFORMMATRIX3FVPROC UniformMatrix3fv;
    void(APIENTRY *FrontFace)(GLenum);
    void(APIENTRY *CullFace)(GLenum);
    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray;
    PFNGLDISABLEVERTEXATTRIBARRAYPROC DisableVertexAttribArray;
    PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer;
    /* 없을 수 있음 (그러면 하나씩) */
    void(APIENTRY *VertexAttribDivisor)(GLuint, GLuint);
    void(APIENTRY *DrawArraysInstanced)(GLenum, GLint, GLsizei, GLsizei);
} G;

static GLint glUrtm, glUrtd, glUrtv;
static GLuint glProg, glProg2, glVbo;
static float glAniso;
static GLint glUbm, glUbd, glUbv;
static GLuint bmT;
static int bmW, bmH;
static void(APIENTRY *glBlendEq)(GLenum);
static GLint glUdf, glUtz, glUvp, glUpj, glUtex, glUts, glUwn, glUwu, glUeye, glUwb, glUwl, glUwc;
#define GLA_P \
    1 /* 1 · 6 · 7: NVIDIA 호환 프로파일에서 고정 기능 배열 (0 꼭짓점 · 3 색 · 8 텍스쳐) 과 겹치지 않는 번호 */
#define GLA_C 6
#define GLA_T 7
#define GLA_F 11
#define GLA_W 12
static const GLuint GLI[8] = {2, 4, 5, 9, 10, 13, 14, 15}; /* 인스턴스 속성 (iM0 iM1 iM2 iS iP iC iG iU) */
static GLuint glIns;
static int glInsOK;

static GLuint glSh(GLenum ty, const char *src) {
    GLuint s = G.CreateShader(ty);
    G.ShaderSource(s, 1, &src, NULL);
    G.CompileShader(s);
    GLint ok = 0;
    G.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char lg[512] = "";
        G.GetShaderInfoLog(s, sizeof lg, NULL, lg);
        rt_sys("GLManager: 셰이더 오류 — %s", lg);
        return 0;
    }
    return s;
}

static void shUni(GLuint p);
/* 붙박이 프로그램 두 판: 0 = 가벼운 판 (그림자 · 현실적인 재질을 쓰지 않는 프레임 — 그 부분을 아예 뺌) · 1 = 다 있는
 * 판 (처음 필요할 때 만듦) */
static const char *glVS2;
static char *glFS2;
static GLuint glProgA, glProgB;
static int glProgBt;
static int shOn, lsOn;
/* 깊이만 쓰는 판 (그림자 지도 · 깊이 먼저 깔기): 0 = 꽉 찬 것 (버림 없음 → GPU 가 화소 계산을 건너뜀) · 1 = 잎 · 디더
 * (버릴 화소만 고름) · JDH_NODEPTHPROG=1 끔 */
/* DEPTHP = 지금 그리는 깊이 판 (1 · 2) · DEPKEEP = 깊이를 지우지 않음 */
static GLuint glProgD[2];
static int glProgDt;
static int DEPTHP, DEPKEEP, PREP;
static GLuint rtProgLink(GLuint v2, GLuint f2);

static int rtDepOK(void) {
    if (!glProgDt) {
        glProgDt = 1;
        if (getenv("JDH_NODEPTHPROG")) return 0;
        static const char *F0 = "#version 120\nvoid main() { gl_FragColor = vec4(1.0); }\n";
        static const char *F1 =
            "#version 120\nuniform sampler2D uS; uniform int uTex; uniform vec2 uTs, uTz; uniform float uDf; "
            "varying vec2 vT; varying float vDf;\n"
            "void main() { float df_ = uDf + vDf; if (df_ != 0.0) { "
            "float dh = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); "
            "if (df_ > 0.0 ? dh >= df_ : dh < -df_) discard; }\n"
            "  if (uTex == 2) { float a = texture2D(uS, vT * uTs, 0.75).a; vec2 g = vT * uTs * uTz; "
            "float md = max(dot(dFdx(g), dFdx(g)), dot(dFdy(g), dFdy(g))), lod = max(0.0, 0.5 * log2(max(md, "
            "1e-8)) + 0.75); if (a * (1.0 + lod * 0.25) < 0.5) discard; } gl_FragColor = vec4(1.0); }\n";
        for (int k = 0; k < 2; k++) {
            GLuint v = glSh(GL_VERTEX_SHADER, glVS2), f = v ? glSh(GL_FRAGMENT_SHADER, k ? F1 : F0) : 0;
            glProgD[k] = f ? rtProgLink(v, f) : 0;
        }
    }
    return glProgD[0] && glProgD[1];
}

static GLuint rtProgMk(int full) {
    const char *DF = full ? "#define SHQ (uShOn > 0)\n#define LSQ (uLsN > 0)\n#define PBQ true\n#define GIQ (uGiOn > 0)\n"
                          : "#define SHQ false\n#define LSQ false\n#define PBQ false\n#define GIQ false\n";
    char *src = jb_alloc(strlen(DF) + strlen(glFS2) + 1);
    /* #version 줄 뒤에 */
    {
        const char *b = glFS2, *e = strchr(b, '\n');
        size_t k = (size_t)(e - b) + 1;
        memcpy(src, b, k);
        strcpy(src + k, DF);
        strcat(src, b + k);
    }
    GLuint v2 = glSh(GL_VERTEX_SHADER, glVS2), f2 = v2 ? glSh(GL_FRAGMENT_SHADER, src) : 0;
    free(src);
    if (!f2) return 0;
    return rtProgLink(v2, f2);
}

static GLuint rtProgLink(GLuint v2, GLuint f2) {
    GLuint P2 = G.CreateProgram();
    G.AttachShader(P2, v2);
    G.AttachShader(P2, f2);
    G.BindAttribLocation(P2, GLA_P, "aP");
    G.BindAttribLocation(P2, GLA_C, "aC");
    G.BindAttribLocation(P2, GLA_T, "aT");
    G.BindAttribLocation(P2, GLA_F, "aF");
    {
        static const char *INAM[8] = {"iM0", "iM1", "iM2", "iS", "iP", "iC", "iG", "iU"};
        for (int q = 0; q < 8; q++) G.BindAttribLocation(P2, GLI[q], INAM[q]);
    }
    G.LinkProgram(P2);
    GLint ok2 = 0;
    G.GetProgramiv(P2, GL_LINK_STATUS, &ok2);
    if (!ok2) return 0;
    GLint pv2;
    G.GetIntegerv(GL_CURRENT_PROGRAM, &pv2);
    G.UseProgram(P2);
    G.Uniform1i(G.GetUniformLocation(P2, "uS"), 0);
    G.Uniform1i(G.GetUniformLocation(P2, "uPal"), 1);
    for (int q = 0; q < 10; q++) {
        char nm[8];
        snprintf(nm, sizeof nm, q < 8 ? "uTL%d" : "uTW%d", q < 8 ? q : q - 8);
        G.Uniform1i(G.GetUniformLocation(P2, nm), 2 + q);
    }
    G.UseProgram((GLuint)pv2);
    return P2;
}

static void rtProgPick(void) {
    if (DEPTHP) {
        glProg2 = glProgD[DEPTHP - 1];
        return;
    }
    int full = shOn || lsOn || GION;
    for (int i = 0; i < nRIT && !full; i++) full = RIT[i].pb[0] > 0;
    if (full && !glProgBt) {
        glProgBt = 1;
        glProgB = rtProgMk(1);
    }
    glProg2 = full && glProgB ? glProgB : glProgA;
}

static int glInit(void) {
    SDL_RendererInfo ri;
    if (SDL_GetRendererInfo(ren, &ri) || !ri.name || strcmp(ri.name, "opengl")) {
        rt_sys("GLManager: OpenGL 그리기를 만들 수 없어 원래 그리기로 그립니다 (%s)", ri.name ? ri.name : "?");
        return 0;
    }
#define GLP(n) \
    if (!(*(void **)&G.n = SDL_GL_GetProcAddress("gl" #n))) { \
        rt_sys("GLManager: gl" #n " 이 없어 원래 그리기로 그립니다"); \
        return 0; \
    }
    GLP(Scissor)
    GLP(TexImage2D)
    GLP(TexSubImage2D)
    GLP(PixelStorei)
    GLP(GenTextures)
    GLP(Finish)
    GLP(GetString) GLP(GetIntegerv) GLP(IsEnabled) GLP(Enable) GLP(Disable) GLP(PolygonOffset) GLP(DepthMask)
        GLP(DepthFunc) GLP(Clear) GLP(ClearDepth) GLP(Viewport) GLP(DrawArrays) GLP(EnableClientState)
            GLP(DisableClientState) GLP(BindTexture) GLP(TexParameteri) GLP(TexParameterf) GLP(GenerateMipmap)
                const char *ver = (const char *)G.GetString(GL_VERSION);
    int ma = 0, mi = 0;
    if (!ver || sscanf(ver, "%d.%d", &ma, &mi) != 2 || ma * 10 + mi < 33) {
        rt_sys("GLManager: OpenGL %s — 3.3 이상이 아니라 원래 그리기로 그립니다", ver ? ver : "?");
        return 0;
    }
    GLint db = 0;
    G.GetIntegerv(GL_DEPTH_BITS, &db);
    if (db < 16) {
        rt_sys("GLManager: 깊이 버퍼가 없어 (%d 비트) 원래 그리기로 그립니다", (int)db);
        return 0;
    }
    GLP(BlendFuncSeparate)
    GLP(ActiveTexture)
    GLP(CreateShader)
    GLP(ShaderSource)
    GLP(CompileShader)
    GLP(GetShaderiv) GLP(GetShaderInfoLog) GLP(CreateProgram) GLP(AttachShader) GLP(BindAttribLocation) GLP(LinkProgram)
        GLP(GetProgramiv) GLP(UseProgram) GLP(GetUniformLocation) GLP(Uniform1i) GLP(Uniform2f) GLP(Uniform3f) GLP(
            Uniform3fv) GLP(Uniform4fv) GLP(Uniform4f) GLP(GenBuffers) GLP(BindBuffer) GLP(BufferData)
            GLP(EnableVertexAttribArray) GLP(DisableVertexAttribArray) GLP(VertexAttribPointer) GLP(DeleteBuffers) GLP(
                Uniform1f) GLP(UniformMatrix3fv) GLP(FrontFace) GLP(CullFace)
#undef GLP
                static const char *VS =
                    "#version 120\nattribute vec3 aP; attribute vec4 aC; attribute vec2 aT; attribute vec4 aF; "
                    "attribute vec3 aW; uniform vec2 uVp, uJt; uniform vec4 uPj; varying vec4 vC; varying vec2 vT; "
                    "varying vec4 vF; varying vec3 vW;\n"
                    "void main() { float z = aP.z; gl_Position = vec4((aP.x * uPj.z / uVp.x * 2.0 - 1.0) * z, "
                    "(1.0 - aP.y * uPj.w / uVp.y * 2.0) * z, z * uPj.x + uPj.y, z); gl_Position.xy += uJt * z; vC = aC; "
                    "vT = aT; vF = aF; vW = aW; }\n";
    static const char *FSH1 =
        "#version 120\nvarying vec4 vC; varying vec2 vT; varying vec4 vF; varying vec3 vW; const float vDf = 0.0;\n";
    static const char *FSH2 =
        "#version 120\nuniform vec4 uCp; varying vec4 vC; varying vec2 vT; varying vec3 vW; varying vec4 vG; "
        "varying vec3 vL; varying float vDf; vec4 vF; uniform float uExr, uGn; uniform vec3 uExf;\n"
        "varying vec3 vN; varying vec4 vB; varying vec4 vK; varying float vPx; uniform vec3 uLt; "
        "uniform float uAmb; uniform int uLn; uniform vec4 uLp[16], uLc[16], uLd[16]; uniform vec4 uMt; "
        "uniform vec3 uMk, uMg; uniform int uLon; uniform vec4 uLo[16], uLoC[16];\n";
    static const char *FS =
        "uniform sampler2D uS; uniform int uTex; uniform vec2 uTs, uTz; uniform float uDf; vec4 C0; bool PB_ = false;\n"
        /* 섞기 방식 (opx.setBlendMode) · uBd = 그리기 전 화면 (오버레이 · 색만 · 밝기만) */
        "uniform int uBm; uniform sampler2D uBd; uniform vec2 uBv;\n"
        "vec4 bmo(vec4 c) { if (uBm <= 0) return c; "
        "if (uBm == 1 || uBm == 3 || uBm == 5) return vec4(c.rgb * c.a, c.a); "
        "if (uBm == 2) return vec4(mix(vec3(1.0), c.rgb, c.a), 1.0);\n"
        "  vec3 d = texture2D(uBd, gl_FragCoord.xy / uBv).rgb, s = c.rgb, r; "
        "vec3 Y = vec3(0.299, 0.587, 0.114); float ld = dot(d, Y), ls = dot(s, Y);\n"
        "  if (uBm == 4) r = mix(2.0 * d * s, 1.0 - 2.0 * (1.0 - d) * (1.0 - s), step(0.5, d)); "
        "else if (uBm == 6) r = s + (ld - ls); else r = d + (ls - ld);\n"
        "  return vec4(clamp(r, 0.0, 1.0), c.a); }\n"
        "uniform int uWn, uWu; uniform vec3 uEye; uniform vec4 uWb[4]; uniform vec4 uWl[4]; uniform vec3 uWc[4];\n"
        "uniform int uTdN; uniform sampler2D uTL0, uTL1, uTL2, uTL3, uTL4, uTL5, uTL6, uTL7, uTW0, uTW1; "
        "uniform vec4 uTdO, uTdH, uTdT[8]; uniform float uTdB;\n"
        /* 가까운 땅 직접 칠하기: 원래 겹 그림 ÷ 구운 해상도로 흐린 겹 그림 (몫은 꼭짓점 몫 그림) → 구운 그림에 곱함 ·
         * 비탈은 법선 쪽 면에 투영 */
        "vec3 tdet() { vec3 dx = dFdx(vW), dy = dFdy(vW), an = abs(cross(dx, dy)); "
        "bool top = an.y >= max(an.x, an.z), sx = an.x > an.z;\n"
        "  vec2 p = top ? vW.xz : (sx ? vec2(vW.z, -vW.y) : vec2(vW.x, -vW.y)), "
        "px = top ? dx.xz : (sx ? vec2(dx.z, -dx.y) : vec2(dx.x, -dx.y)), "
        "py = top ? dy.xz : (sx ? vec2(dy.z, -dy.y) : vec2(dy.x, -dy.y)); "
        "float m2 = max(dot(px, px), dot(py, py));\n"
        "  float dist = length(vW - uEye); if (dist > uTdH.z) return vec3(1.0); "
        "vec2 wu = vec2((vW.x - uTdO.x) * uTdO.z, (vW.z - uTdO.y) * uTdO.w); if (uTdH.x < 0.0) { "
        "vec2 nn = 0.5 / -uTdH.xy; wu = (floor(wu * nn) + 0.5) / nn; } else wu += uTdH.xy; "
        "vec4 w0 = texture2D(uTW0, wu), w1 = texture2D(uTW1, wu); vec3 hi = vec3(0.0), lo = vec3(0.0);\n"
        "  #define TL(k, S, W) if (uTdT[k].y > 0.0 && W > 0.004) { "
        "vec2 uv = p * uTdT[k].x + (top ? uTdT[k].zw : vec2(sx ? uTdT[k].w : uTdT[k].z, 0.0)); "
        "float al = 0.5 * log2(max(m2 * uTdT[k].x * uTdT[k].x * uTdT[k].y * uTdT[k].y, 1e-10)), "
        "lb = log2(max(uTdT[k].y * uTdT[k].x / uTdB, 1e-6)); vec3 h = texture2D(S, uv).rgb; hi += W * h; "
        "lo += W * (lb > al + 0.2 ? texture2D(S, uv, lb - al).rgb : h); }\n"
        "  TL(0, uTL0, w0.r) TL(1, uTL1, w0.g) TL(2, uTL2, w0.b) TL(3, uTL3, w0.a) TL(4, uTL4, w1.r) TL(5, "
        "uTL5, w1.g) TL(6, uTL6, w1.b) TL(7, uTL7, w1.a) \n"
        "  #undef TL\n"
        "  if (uTdH.w > 0.5) return uTdH.w < 1.5 ? hi : uTdH.w < 2.5 ? lo : uTdH.w < 3.5 ? w0.rgb : vec3(w0.a, w1.r, w1.g);\n"
        "  float lh = dot(hi, vec3(0.299, 0.587, 0.114)), ll = dot(lo, vec3(0.299, 0.587, 0.114)); "
        "if (ll < 0.02) return vec3(1.0); float lr = clamp(lh / ll, 0.3, 2.5); "
        "vec3 r = mix(vec3(lr), clamp(hi / max(lo, vec3(0.04)), 0.5, 2.0), 0.25); "
        "return mix(vec3(1.0), r, 1.0 - smoothstep(0.6 * uTdH.z, uTdH.z, dist)); }\n"
        "uniform vec4 uWq, uWk[4]; vec4 wK = vec4(1.0, 0.0, 0.0, 0.0); float wS = 1.0;\n"
        "vec2 wqH(vec2 c, float n) { c = mod(c, n); "
        "vec3 q = fract(vec3(c.xyx) * vec3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); "
        "return fract((q.xx + q.yz) * q.zy); }\n"
        "float wqN(vec2 p, float n) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); "
        "return mix(mix(wqH(i, n).x, wqH(i + vec2(1.0, 0.0), n).x, f.x), mix(wqH(i + vec2(0.0, 1.0), n).x, "
        "wqH(i + vec2(1.0, 1.0), n).x, f.x), f.y); }\n"
        "float wqE(vec2 p, float n, float t) { vec2 i = floor(p), f = p - i; float a = 9.0, b = 9.0; "
        "for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { "
        "vec2 g = vec2(float(x), float(y)), h = wqH(i + g, n), d = g + 0.5 + 0.42 * sin(t + 6.2831853 * h) "
        "- f; float m = length(d); if (m < a) { b = a; a = m; } else if (m < b) b = m; } return b - a; }\n"
        "float wqNet(vec2 p, float soft) { float t = wK.y, px = max(length(dFdx(p)), length(dFdy(p))); "
        "p += 0.9 * (vec2(wqN(p / 4.0 + vec2(0.09 * t, 0.0), 512.0), wqN(p / 4.0 + vec2(37.0, 0.09 * t), "
        "512.0)) - 0.5) * 2.0 + 0.95 * (vec2(wqN(p, 2048.0), wqN(p + 19.0, 2048.0)) - 0.5) "
        "+ 0.42 * sin(p.yx * 1.69961 + vec2(0.31, -0.27) * t + vec2(0.0, 1.7)) "
        "+ 0.17 * sin(p.yx * 3.89937 + vec2(-0.6, 0.5) * t);\n"
        "  float k = px / 2.0, fk = 1.0 - smoothstep(0.012, 0.075, k), e = wqE(p / 2.0, 1024.0, 0.8 * t), "
        "w = 0.03 + soft + 2.0 * k; return (1.0 - smoothstep(0.0, w, e)) * (0.03 + soft) / w * fk; }\n"
        "vec3 wqT(vec3 wc, float x) { float m = max(wc.r, max(wc.g, wc.b)); "
        "vec3 r = 1.0 - wc / max(m, 0.02); return exp(-x * (0.5 + 1.7 * r * sqrt(r))); } "
        "vec3 wqS(vec3 wc, float d) { vec3 t = wqT(wc, 1.0); "
        "return mix(wc, t * 0.84 / max(t.r, max(t.g, t.b)), 0.8 * exp(-0.55 * d)); }\n"
        "void wqSurf(inout vec4 c) { float bd = 1e9; for (int k = 0; k < 4; "
        "k++) if (k < uWn && uWl[k].z > 0.5 && vW.x >= uWb[k].x && vW.x <= uWb[k].y && vW.z >= uWb[k].z && "
        "vW.z <= uWb[k].w && abs(vW.y - uWl[k].x) < bd) { bd = abs(vW.y - uWl[k].x); wK = uWk[k]; "
        "wS = uWl[k].w; } if (bd > 1e8 || wK.x <= 0.0) return;\n"
        "  vec2 p = vW.xz * wS + wK.zw; float br = smoothstep(0.38, 0.72, "
        "0.6 * wqN(p / 2.0 + vec2(0.10 * wK.y, 7.0), 1024.0) + 0.4 * wqN(p * 1.0 + vec2(3.0, -0.16 * wK.y), "
        "2048.0)); float n = min(1.0, 1.3 * wqNet(p, 0.0)) * br * 0.8 + 0.10 * wqNet(p, 0.22) * br; "
        "n = min(0.95, n * wK.x); float l = clamp(dot(c.rgb, vec3(0.4)) + 0.55, 0.0, 1.0); "
        "c.rgb = mix(c.rgb, vec3(0.86, 0.97, 0.97) * l, n); c.a = max(c.a, n); }\n"
        "uniform vec4 uWf[24];\n"
        "void wqWake(inout vec4 c) { float f = 0.0, g = 0.0; for (int i = 0; i < 24; i++) { vec4 w = uWf[i]; "
        "if (w.w <= 0.0) break; vec2 d = vW.xz - w.xy; float q = dot(d, d) / (w.z * w.z); if (q < 9.0) { "
        "f += w.w * exp(-2.0 * q); float e = (sqrt(q) - 1.6) / 0.17; g += w.w * exp(-e * e); } }\n"
        "  if (f + g < 0.01) return; f = 1.0 - exp(-1.3 * f); vec2 p = vW.xz + uWq.zw; "
        "float t = uWq.y, n = 0.4 * wqN(p * 3.0 + vec2(0.35 * t, 0.0), 6144.0) "
        "+ 0.35 * wqN(p * 7.0 - vec2(0.0, 0.5 * t), 14336.0) + 0.25 * wqN(p * 17.0 + vec2(0.4 * t), "
        "34816.0);\n"
        "  float fo = smoothstep(0.66, 1.25, f * 0.75 + n * 0.75) * min(1.0, 2.0 * f) * 0.8, "
        "mk = (uWq.x > 2.5 ? 0.62 : 0.3) * f, rg = uWq.x > 2.5 ? 0.4 * min(1.0, g) * smoothstep(0.3, 0.7, n) "
        ": 0.0, l = clamp(dot(c.rgb, vec3(0.4)) + 0.55, 0.0, 1.0);\n"
        "  c.rgb = mix(c.rgb, vec3(0.60, 0.93, 0.90) * l, mk); fo = max(fo, rg); "
        "c.rgb = mix(c.rgb, vec3(0.95, 1.0, 1.0) * l, fo); c.a = max(c.a, max(fo, mk)); }\n"
        "vec3 wat(inout vec4 c, out vec3 wc) { wc = vec3(0.0); if (uWn == 0) return vec3(0.0); "
        "if (uWq.x > 1.5 && uTex == 0 && vT.x > 8000.0) { wqSurf(c); wqWake(c); } vec3 d = vW - uEye; "
        "float dist = length(d), L = 0.0, lv = 0.0, ka = 0.0, wq = 0.0; int j = uWu;\n"
        "  if (j < 0) for (int k = 0; k < 4; "
        "k++) if (j < 0 && k < uWn && vW.x >= uWb[k].x && vW.x <= uWb[k].y && vW.z >= uWb[k].z && vW.z <= "
        "uWb[k].w && vW.y < uWl[k].x) j = k;\n"
        "  if (j < 0) return vec3(0.0);\n"
        "  for (int k = 0; k < 4; k++) if (k == j) { lv = uWl[k].x; ka = uWl[k].y; wq = uWl[k].z; "
        "wS = uWl[k].w; wK = uWk[k]; wc = uWc[k]; }\n"
        "  if (uWu < 0) { float dy = uEye.y - vW.y; L = dy > 1e-6 ? dist * (lv - vW.y) / dy : dist; }\n"
        "  else { float dy = vW.y - uEye.y; L = (vW.y < lv || dy <= 0.661 * dist) ? dist : dist * (lv - uEye.y) / dy; }\n"
        "  L = clamp(L, 0.0, dist); if (uWq.x < 0.5 || wq < 0.5) return vec3(1.0 - exp(-ka * L)); vec2 p = vW.xz + uWq.zw;\n"
        "  if (uWq.x > 2.5) ka *= 0.55 + 0.9 * smoothstep(0.25, 0.75, 0.65 * wqN(p / 32.0, 64.0) + 0.35 * wqN(p / 8.0 + 5.0, 256.0));\n"
        "  float dp = lv - vW.y; if (uWq.x > 1.5 && dp > 0.0 && wK.x > 0.0) "
        "c.rgb *= 1.0 + 0.45 * wK.x * wqNet((vW.xz + 0.35 * dp) * wS + wK.zw, 0.16) * smoothstep(0.3, 0.7, "
        "wqN((vW.xz * wS + wK.zw) / 4.0 + vec2(11.0, 0.05 * wK.y), 512.0)) * exp(-0.5 * ka * dp) "
        "* smoothstep(0.0, 0.4, dp); vec3 T = wqT(wc, ka * L); wc = wqS(wc, ka * max(dp, 0.0)); "
        "return 1.0 - T; }\n"
        /* 수가 아닌 값 (NaN) 화소 = 0 (8 비트 판에서는 저절로 0 · 실수 판에서는 블룸이 화면 가득 퍼뜨림) */
        "vec4 fin(vec4 c) { float s = c.r + c.g + c.b + c.a; return s > -1e6 && s < 1e6 ? c : vec4(0.0); }\n"
        "void shade() { float df_ = uDf + vDf; if (df_ != 0.0) { "
        "float dh = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); "
        "if (df_ > 0.0 ? dh >= df_ : dh < -df_) discard; }\n"
        "  vec4 c = C0; if (uTex >= 1 && !PB_) c *= uTex == 2 ? texture2D(uS, vT * uTs, 0.75) "
        ": texture2D(uS, vT * uTs); if (uTex == 2) { vec2 g = vT * uTs * uTz; "
        "float md = max(dot(dFdx(g), dFdx(g)), dot(dFdy(g), dFdy(g))), lod = max(0.0, 0.5 * log2(max(md, "
        "1e-8)) + 0.75); c.a *= 1.0 + lod * 0.25; if (c.a < 0.5) discard; c.a = 1.0; } "
        "if (uTdN > 0 && uTex == 1) { if (uTdH.w > 0.5) c.rgb = tdet(); else c.rgb *= tdet(); } "
        "if (c.a < 0.004) discard; vec3 wc; vec3 w = wat(c, wc); "
        "if (uWu >= 0) c.rgb = mix(mix(c.rgb, vF.rgb, vF.a), wc, w); "
        "else c.rgb = mix(mix(c.rgb, wc, w), vF.rgb, vF.a); gl_FragColor = fin(bmo(c)); }\n";
    /* 해 그림자: 이 점 w · 법선 n → 햇빛이 닿는 몫 0 ~ 1 (지도 두 장) · shK = 이미 빛까지 셈한 색에 곱할 값 (둘레
     * 빛은 남김) */
    static const char *SHG =
        "uniform int uShOn; uniform sampler2D uShM; "
        "uniform vec3 uShE, uShR, uShU, uShF, uShL, uShC, uSnE, uSnC; uniform vec4 uShP, uShQ; "
        "uniform vec3 uSnP;\n"
        "uniform vec3 uSfE, uSfC, uSfP; uniform vec4 uShA; uniform int uLsN; uniform vec4 uLsP[4], uLsZ[4]; "
        "uniform vec3 uLsR[4], uLsU[4];\n"
        /* 지도 칸 o 안의 자리 p: 3 × 3 쌍선형 */
        "float shB(vec2 p, vec2 o, float dr) { vec2 b = floor(p), f = p - b; float v = 0.0;\n"
        "  for (int j = 0; j < 4; j++) { float wy = j == 0 ? 1.0 - f.y : j == 3 ? f.y : 1.0; for (int i = 0; "
        "i < 4; i++) { float wx = i == 0 ? 1.0 - f.x : i == 3 ? f.x : 1.0; "
        "if (dr <= texture2D(uShM, (b + vec2(float(i) - 0.5, float(j) - 0.5) + o) * uShA.xy).r) "
        "v += wx * wy; } }\n"
        "  return v / 9.0; }\n"
        /* 거리에 따른 번짐 (단계 3): 가리는 것까지의 평균 거리를 재고, 멀수록 넓게 흐림 · k = (해 번짐, 빛 크기, 찾는
         * 넓이 m) · tn = 면이 기운 정도 · 찾은 것이 없거나 좁으면 위의 고른 읽기 */
        "float shP(vec2 p, vec2 o, float S, float cz, float dr, vec2 ab, float ppm, vec3 k, float tn) { "
        "float no = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, "
        "0.00583715)))), R = clamp(k.z * ppm, 2.0, 28.0), zs = 0.0, c = 0.0;\n"
        "  for (int i = 0; i < 10; i++) { float r = sqrt((float(i) + 0.5) / 10.0) * R, a = float(i) "
        "* 2.3999632 + no; vec2 q = clamp(p + 0.5 + vec2(cos(a), sin(a)) * r, vec2(1.0), vec2(S - 1.0)); "
        "float zb = ab.y / (texture2D(uShM, (q + o) * uShA.xy).r * 2.0 - 1.0 - ab.x); "
        "if (zb < cz - (r + 1.0) * tn / ppm) { zs += zb; c += 1.0; } }\n"
        "  float h = shB(p, o, dr); if (c < 0.5) return h; zs /= c; "
        "float w = min((k.x + k.y / zs) * (cz - zs) * ppm, 32.0); if (w < 1.5) return h; float v = 0.0;\n"
        "  for (int i = 0; i < 24; i++) { float r = sqrt((float(i) + 0.5) / 24.0) * w, a = float(i) "
        "* 2.3999632 + no; vec2 q = clamp(p + 0.5 + vec2(cos(a), sin(a)) * r, vec2(1.0), vec2(S - 1.0)); "
        "float z = cz - r * tn / ppm; if ((ab.y / z + ab.x + 1.0) * 0.5 <= texture2D(uShM, (q + o) "
        "* uShA.xy).r) v += 1.0; }\n"
        "  return mix(h, v / 24.0, clamp((w - 1.5) / 1.5, 0.0, 1.0)); }\n"
        "float shT(vec3 w, vec3 E, float fl, vec2 o, float nl) { vec3 d = w - E; "
        "float S = uShP.x, cz = dot(d, uShF); "
        "vec2 p = vec2(dot(d, uShR), dot(d, uShU)) * fl / cz + 0.5 * S - 0.5; "
        "if (p.x < 2.0 || p.y < 2.0 || p.x > S - 4.0 || p.y > S - 4.0) return 1.0;\n"
        "  float dr = (uShQ.w / cz + uShQ.z + 1.0) * 0.5; "
        "if (uShA.z > 2.5) return shP(p, o, S, cz, dr, uShQ.zw, fl / cz, vec3(0.018, 0.0, 0.45), min(4.0, "
        "sqrt(max(0.0, 1.0 - nl * nl)) / max(nl, 0.05))); return shB(p, o, dr); }\n"
        "float shV(vec3 w, vec3 n) { float nl = dot(n, uShL); if (nl <= 0.0) return 1.0; "
        "float sn = 0.6 + 2.6 * sqrt(max(0.0, 1.0 - nl * nl)); vec3 hd = w - uShC; "
        "float ed = smoothstep(0.75, 1.0, length(hd - uShL * dot(hd, uShL)) / uShP.z), en = 1.0, v = 1.0;\n"
        "  if (uSnP.x > 0.0) { vec3 h2 = w - uSnC; "
        "en = smoothstep(0.75, 0.95, length(h2 - uShL * dot(h2, uShL)) / uSnP.x); "
        "if (en < 1.0) v = shT(w + n * (uSnP.z * sn), uSnE, uSnP.y, vec2(uShP.x, 0.0), nl); }\n"
        "  if (en > 0.0) { float vz = 1.0; if (uSfP.x > 0.0 && ed > 0.0) { vec3 h3 = w - uSfC; "
        "float e3 = smoothstep(0.75, 1.0, length(h3 - uShL * dot(h3, uShL)) / uSfP.x); "
        "if (e3 < 1.0) vz = mix(shT(w + n * (uSfP.z * sn), uSfE, uSfP.y, vec2(0.0, uShP.x), nl), 1.0, e3); }\n"
        "    float vf = ed < 1.0 ? mix(shT(w + n * (uShP.w * sn), uShE, uShP.y, vec2(0.0), nl), vz, ed) "
        ": vz; v = mix(v, vf, en); } return v; }\n"
        /* 빛 그림자 (opx.setLightShadow): 빛 k (자리 lp · 원뿔 방향 ld) 가 이 점에 닿는 몫 0 ~ 1 */
        "float lsV(int k, vec3 lp, vec3 ld, vec3 w, vec3 n) { vec4 P = uLsP[k], Z = uLsZ[k]; "
        "vec3 d = w - lp; float dl = length(d), nl = max(-dot(n, d) / max(dl, 1e-4), 0.05), "
        "st = sqrt(max(0.0, 1.0 - nl * nl)); d += n * (dl / Z.z * (0.8 + 2.6 * st)); vec2 p, o = P.xy; "
        "float cz;\n"
        "  if (Z.w > 0.5) { cz = dot(d, ld); p = vec2(dot(d, uLsR[k]), dot(d, uLsU[k])); } else { "
        "vec3 a = abs(d); if (a.x >= a.y && a.x >= a.z) { float s = d.x > 0.0 ? 1.0 : -1.0; cz = a.x; "
        "p = vec2(s * d.z, d.y); o.x += s > 0.0 ? 0.0 : P.z; }\n"
        "    else if (a.y >= a.z) { float s = d.y > 0.0 ? 1.0 : -1.0; cz = a.y; p = vec2(s * d.x, d.z); "
        "o += vec2(s > 0.0 ? 0.0 : P.z, P.z); } else { float s = d.z > 0.0 ? 1.0 : -1.0; cz = a.z; "
        "p = vec2(-s * d.x, d.y); o += vec2(s > 0.0 ? 0.0 : P.z, 2.0 * P.z); } }\n"
        "  if (cz < 0.02) return 1.0; p = clamp(p * Z.z / cz + 0.5 * P.z - 0.5, vec2(1.0), vec2(P.z - 3.0)); "
        "float dr = (Z.y / cz + Z.x + 1.0) * 0.5, v = uShA.z > 2.5 ? shP(p, o, P.z, cz, dr, Z.xy, Z.z / cz, "
        "vec3(0.0, 0.07, 0.12), min(4.0, st / nl)) : shB(p, o, dr); return mix(1.0, v, P.w); }\n"
        "float shK(vec3 w, vec3 n) { float v = shV(w, n); if (v >= 0.999) return 1.0; "
        "float k = uShQ.y * max(dot(n, uShL), 0.0); "
        "return clamp((uShQ.x + (1.0 - uShQ.x) * k * v) / max(1e-3, uShQ.x + (1.0 - uShQ.x) * k), 0.0, 1.0); "
        "}\n"
        "vec3 shFN(vec3 w, vec3 eye) { vec3 n = normalize(cross(dFdx(w), dFdy(w))); return dot(n, eye - w) < 0.0 ? -n : n; }\n";
    static const char *FSM1 =
        "uniform int uRtM; uniform sampler2D uRtD; uniform vec2 uRtV; uniform vec3 uCe, uCr, uCu, uCf; "
        "uniform vec3 uCv;\nvoid main() { if (uRtM > 0) { "
        "float zf = texture2D(uRtD, gl_FragCoord.xy / uRtV).b; "
        "bool f = zf > 0.0 && 1.0 / gl_FragCoord.w < zf * 0.9999; "
        "if ((uRtM == 1 && f) || (uRtM == 2 && !f)) discard; } C0 = vC; if ((uShOn > 0 || uGiOn > 0) && vC.a > 0.98) { "
        "float z = 1.0 / gl_FragCoord.w; vec2 q = (gl_FragCoord.xy - uCv.xy * 0.5) / uCv.z * z; "
        "vec3 w = uCe + uCr * q.x + uCu * q.y + uCf * z, n = shFN(w, uCe); float sk = uShOn > 0 ? shK(w, n) : 1.0; "
        "C0.rgb *= sk; if (uGiOn > 0) C0.rgb *= giK(w, n, (vec3(giT0(n)) + giLc(w, n)) * sk); } shade(); }\n";
    /* 붙박이 지형: 조각 꼭짓점 (세계 자리 · 빛 · 먼 풀밭색) 은 GPU 에 한 번 올려 두고 카메라만 넘김 — 안개 · 먼
     * 풀밭은 픽셀마다 (projPush 와 같은 식) */
    static const char *FSM2 =
        /* opx.setPixeLight: vPx 1 = 모델 (해 + 빛을 화소마다 · 보간한 법선) · 2 = 붙박이 지형 · 풀 (해는 꼭짓점
         * 그대로 · optix 빛만 화소마다 · 화면 미분 법선) — opxF 와 같은 식 */
        "vec3 pxL(vec3 n) { vec3 lc = vec3(0.0); for (int k = 0; k < 16; k++) { if (k >= uLn) break; "
        "vec3 d = uLp[k].xyz - vW; float dd = dot(d, d); if (dd > uLp[k].w) continue;\n"
        "    float dl = sqrt(dd), f = dl < 1e-6 ? 1.0 : max(0.0, dot(n, d) / dl); if (f <= 0.0) continue; "
        "float kk = 1.0 - dd / uLp[k].w; f *= 2.4 * uLc[k].w / (1.0 + dd / (16.0 * uLc[k].w)) * kk * kk;\n"
        "    if (uLd[k].w > -1.5 && dl > 1e-6) { float ca = -dot(d, uLd[k].xyz) / dl, c0 = uLd[k].w; "
        "if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { "
        "float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } }\n"
        "    if (LSQ && k < uLsN) f *= lsV(k, uLp[k].xyz, uLd[k].xyz, vW, n); lc += f * uLc[k].rgb; }\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLon) break; vec3 d = uLo[k].xyz - vW; "
        "float dd = dot(d, d), dl = sqrt(dd), f = dl < 1e-9 ? 1.0 : max(0.0, dot(n, d) / dl); "
        "lc += f * uLo[k].w / (1.0 + dd / 16.0) * uLoC[k].rgb; }\n" /* 광원 오브젝트 (예전 빛) — CPU 와 같은 식 */
        "  return lc; }\n"
        /* 금속 (거울 그림): metalCol 과 같은 식을 화소마다 — 하늘 · 땅 반사 + 해 반짝임 + optix 빛 반짝임 */
        "float SV_ = 1.0;\n"
        "vec3 mtl(vec3 n, vec3 base) { vec3 v = normalize(vW - uEye), r = reflect(v, n); "
        "float t = clamp((r.y + 0.6) / 1.0, 0.0, 1.0); t = t * t * (3.0 - 2.0 * t);\n"
        "  float rl = max(0.0, dot(r, uLt)), r2 = rl * rl, r4 = r2 * r2, sp = ((rl > 0.85 ? pow(rl, 60.0) "
        "* 320.0 : 0.0) + r4 * r4 * 40.0) * SV_; "
        "float q = clamp((uMt.w - 0.9) / 0.1, 0.0, 1.0), ex = 300.0 + 2700.0 * q, "
        "ka = 2.5 * (1.0 + 5.0 * q), kb = 0.4 * (1.0 - 0.9 * q); vec3 lg = vec3(0.0);\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 dl = uLp[k].xyz - vW; "
        "float dd = dot(dl, dl), R2 = 576.0 * uLc[k].w; if (dd > R2 || dd < 1e-10) continue; "
        "float s2 = dot(r, dl) / sqrt(dd); if (s2 <= 0.6) continue; float kk = 1.0 - dd / R2;\n"
        "    lg += uLc[k].rgb * uLc[k].w * (pow(s2, ex) * ka + pow(s2, 24.0) * kb) * kk * kk / (1.0 + dd * 0.05) * 3.0; }\n"
        "  return min(vec3(1.0), base * (1.0 - uMt.w) + uMt.rgb * (mix(uMg, uMk, t) + vec3(sp / 255.0) + lg) * uMt.w); }\n"
        "vec4 pxLit() { if (vPx < 1.5) { vec3 n = normalize(vN); if (SHQ) SV_ = shV(vW, n); "
        "float li = (uAmb + (1.0 - uAmb) * max(0.0, dot(n, uLt)) * SV_) * vK.a; "
        "if (uTex == 2) li = (uAmb + (1.0 - uAmb) * (0.62 * max(0.0, dot(n, uLt)) "
        "* SV_ + 0.38 * (0.55 + 0.45 * dot(n, uLt)) * (0.45 + 0.55 * SV_))) * vK.a; "
        "vec3 lt = vec3(li) + pxL(n); if (GIQ) lt *= giK(vW, n, lt); "
        "vec3 bc = min(vB.rgb * lt + vK.rgb, vec3(1.0)); if (uMt.w > 0.0) bc = mtl(n, bc); "
        "return vec4(bc, vB.a); }\n"
        "  vec3 n = normalize(cross(dFdx(vW), dFdy(vW))); if (dot(n, uEye - vW) < 0.0) n = -n; "
        "float sk = SHQ ? shK(vW, n) : 1.0; vec3 lp = pxL(n), c = vC.rgb * sk + vB.rgb * lp; "
        "if (GIQ) c *= giK(vW, n, vec3(giT0(n) * sk) + lp); return vec4(min(c, vec3(1.0)), vC.a); }\n"
        /* opx.setMaterial: 현실적인 재질 (금속 · 거칠기) — 선형 빛으로 셈 (GGX · 스미스 · 슐리크) · 둘레 빛은 하늘 ·
         *   땅 두 색을 거칠기만큼 섞음 · 정면에서 받은 빛의 밝기는 보통 재질과 같음
         *   uPb = (켬, 금속, 거칠기, 1 노말 · 2 가림거칠기금속 · 4 발광 그림) · uPe = (발광 색, 노말 세기) · 그림은
         *     땅 겹 그림 자리 (uTL0 ~ 2) 를 같이 씀 (지형과 겹쳐 쓰는 일이 없음) */
        "uniform vec4 uPb, uPe; uniform float uHdr; uniform int uEnv; uniform sampler2D uEnA, uEnB; uniform vec3 uEnC, uEnL, uEnH;\n"
        /* 환경 반사: uEnA = 또렷한 둘레 그림 · uEnB = 거칠기별 흐린 그림 5 칸 + 받는 빛 1 칸 · uEnv 2 = 반사 구역
         * (상자 벽까지의 거리로 비치는 자리를 바로잡음) */
        "vec2 enU(vec3 d) { return vec2(atan(d.z, d.x) * 0.15915494 + 0.5, acos(clamp(d.y, -1.0, 1.0)) * 0.31830989); }\n"
        "vec3 enB(vec2 u, float k) { return texture2D(uEnB, vec2(u.x, (k * 64.0 + clamp(u.y * 64.0, 0.5, 63.5)) / 384.0)).rgb; }\n"
        "vec3 enR(vec3 r, float ro) { if (uEnv > 1) { vec3 t = max((uEnH - vW) / r, (uEnL - vW) / r); "
        "float k = min(t.x, min(t.y, t.z)); if (k > 0.0) r = normalize(vW + r * k - uEnC); }\n"
        "  vec2 u = enU(r); vec3 a = texture2D(uEnA, u).rgb, a2 = texture2D(uEnA, vec2(fract(u.x + 0.5) "
        "- 0.5, u.y)).rgb; if (abs(u.x - 0.5) > 0.25) a = a2;\n"
        "  if (ro < 0.15) return mix(a, enB(u, 0.0), clamp((ro - 0.05) / 0.1, 0.0, 1.0)); "
        "if (ro < 0.3) return mix(enB(u, 0.0), enB(u, 1.0), (ro - 0.15) / 0.15); "
        "if (ro < 0.5) return mix(enB(u, 1.0), enB(u, 2.0), (ro - 0.3) / 0.2);\n"
        "  if (ro < 0.7) return mix(enB(u, 2.0), enB(u, 3.0), (ro - 0.5) / 0.2); "
        "return mix(enB(u, 3.0), enB(u, 4.0), (ro - 0.7) / 0.3); }\n"
        "vec3 gx(vec3 n, vec3 v, vec3 l, float nv, float a, vec3 f0, vec3 dif, vec3 rad) { "
        "float nl = dot(n, l); if (nl <= 0.0) return vec3(0.0); vec3 h = normalize(v + l); "
        "float nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0), a2 = a * a;\n"
        "  float d = nh * nh * (a2 - 1.0) + 1.0, D = a2 / (d * d), "
        "V = 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 1e-4); "
        "vec3 F = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);\n"
        "  return (dif * (1.0 - F) + min(D * V, 200.0) * F) * rad * nl; }\n"
        "vec4 pbr() { vec4 tx = uTex >= 1 ? texture2D(uS, vT * uTs) : vec4(1.0); "
        "vec3 n = normalize(vN), v = normalize(uEye - vW); "
        "float me = uPb.y, ro = uPb.z, ao = 1.0, fl = uPb.w; bool fe = fl > 3.5; if (fe) fl -= 4.0; "
        "bool fo = fl > 1.5; if (fo) fl -= 2.0;\n"
        "  if (fl > 0.5) { vec3 p1 = dFdx(vW), p2 = dFdy(vW), q2 = cross(p2, n), q1 = cross(n, p1); "
        "vec2 a = dFdx(vT), b = dFdy(vT); vec3 T = q2 * a.x + q1 * b.x, B = q2 * a.y + q1 * b.y; "
        "float im = 1.0 / sqrt(max(max(dot(T, T), dot(B, B)), 1e-24)); "
        "vec3 m = texture2D(uTL0, vT).xyz * 2.0 - 1.0; m.xy *= uPe.w; "
        "if (dot(cross(p1, p2), n) < 0.0) im = -im; "
        "n = normalize(T * (im * m.x) - B * (im * m.y) + n * m.z); }\n"
        "  if (fo) { vec3 o = texture2D(uTL1, vT).rgb; ao = o.r; ro *= o.g; me *= o.b; } "
        "ro = clamp(ro, 0.045, 1.0); vec3 al = pow(vB.rgb * tx.rgb, vec3(2.2)), f0 = mix(vec3(0.04), al, "
        "me), dif = al * (1.0 - me); float nv = max(dot(n, v), 1e-3), a = ro * ro, A = pow(uAmb, 2.2), "
        "K = pow(vK.a, 2.2);\n"
        "  vec3 gn_ = normalize(vN); SV_ = (SHQ ? shV(vW, gn_) : 1.0) * smoothstep(0.0, 0.12, dot(gn_, "
        "uLt)); vec3 c = gx(n, v, uLt, nv, a, f0, dif, vec3((1.0 - A) * K * SV_));\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 d = uLp[k].xyz - vW; "
        "float dd = dot(d, d); if (dd > uLp[k].w || dd < 1e-10) continue; "
        "float dl = sqrt(dd), kk = 1.0 - dd / uLp[k].w, f = 2.4 * uLc[k].w / (1.0 + dd / (16.0 * uLc[k].w)) "
        "* kk * kk;\n"
        "    if (uLd[k].w > -1.5) { float ca = -dot(d, uLd[k].xyz) / dl, c0 = uLd[k].w; "
        "if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { "
        "float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } }\n"
        "    if (LSQ && k < uLsN) f *= lsV(k, uLp[k].xyz, uLd[k].xyz, vW, normalize(vN)); "
        "c += gx(n, v, d / dl, nv, a, f0, dif, pow(uLc[k].rgb * f, vec3(2.2))); }\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLon) break; vec3 d = uLo[k].xyz - vW; "
        "float dd = dot(d, d); if (dd < 1e-10) continue; "
        "c += gx(n, v, d / sqrt(dd), nv, a, f0, dif, pow(uLo[k].w / (1.0 + dd / 16.0) * uLoC[k].rgb, "
        "vec3(2.2))); }\n"
        "  vec3 r = reflect(-v, n), S = pow(uMk, vec3(2.2)), Gd = pow(uMg, vec3(2.2)); "
        "float w = mix(0.12, 1.0, ro); vec3 ev = mix(Gd, S, smoothstep(-w, w, r.y + 0.05)), "
        "ir = vec3(mix(0.75, 1.2, n.y * 0.5 + 0.5)); if (uEnv > 0) { ev = enR(r, ro); ir = enB(enU(n), 5.0); "
        "}\n"
        "  vec4 q = ro * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04); "
        "float a4 = min(q.x * q.x, exp2(-9.28 * nv)) * q.x + q.y; vec2 ab = vec2(-1.04, 1.04) * a4 + q.zw;\n"
        "  vec3 ga = dif * A * ir * K; if (GIQ) { vec3 g = giG(vW, normalize(vN)); ga = dif * g; "
        "ev *= clamp(dot(g, vec3(0.33)) / max(A, 1e-3), 0.0, 1.0); } c += (ev * (f0 * ab.x + ab.y) * K + ga) * ao; vec3 em = pow(vK.rgb, vec3(2.2)); "
        "if (fe) em += pow(texture2D(uTL2, vT).rgb, vec3(2.2)) * uPe.rgb; else em += uPe.rgb; c += em;\n"
        "  c = pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); if (uHdr < 0.5) c = min(c, vec3(1.0)); return vec4(c, vB.a * tx.a); }\n"
        "void main() { if (uCp.w > -1e29 && dot(uCp.xyz, vW) < uCp.w) discard; C0 = vC; "
        "if (PBQ && vPx > 2.5) { PB_ = true; C0 = pbr(); } "
        "else if (vPx > 0.5 && (uLn > 0 || uLon > 0) || vPx > 0.5 && vPx < 1.5) C0 = pxLit(); "
        "else if (SHQ || GIQ) { vec3 n = dot(vN, vN) > 0.1 ? normalize(vN) : shFN(vW, uEye); "
        "float sk_ = SHQ ? shK(vW, n) : 1.0; if (uTex == 2) sk_ = 0.4 + 0.6 * sk_; C0.rgb *= sk_; "
        "if (GIQ) C0.rgb *= giK(vW, n, vec3(giT0(n) * sk_)); } float dist = length(vW - uEye), A = 0.0; "
        "if (uExr > 0.0 && dist > uExr) A = min(1.0, (dist - uExr) / uExr); vec3 gc = uExf; float F = A;\n"
        "  if (uGn > 0.0 && vG.a > 0.002) { float t = clamp((dist - 0.45 * uGn) / (0.5 * uGn), 0.0, 1.0); "
        "t = t * t * (3.0 - 2.0 * t); float g = t * vG.a;\n"
        "    if (g > 0.0) { vec3 G3 = min(vG.rgb / vG.a * vL, vec3(1.0)); "
        "float B = 1.0 - (1.0 - g) * (1.0 - A); gc = (G3 * g * (1.0 - A) + uExf * A) / B; F = B; } }\n"
        "  vF = vec4(gc, F); shade(); }\n";
    static const char *VS2 =
        "#version 120\ninvariant gl_Position;\nattribute vec3 aP; attribute vec4 aC; attribute vec2 aT; "
        "attribute vec4 aF; uniform vec2 uVp, uJt; uniform vec4 uPj; uniform vec3 uE, uR, uU, uFw; "
        "uniform float uFl; uniform vec4 uCol;\n"
        "uniform int uMd; uniform sampler2D uPal; uniform vec2 uPl; uniform mat3 uM; "
        "uniform vec3 uMs, uMp, uGl, uLt; uniform float uAmb, uSky, uSm; uniform vec4 uUv, uIm, uMt; "
        "uniform int uLon, uVx, uLn; uniform vec4 uLp[16], uLc[16], uLd[16], uLo[16], uLoC[16]; "
        "uniform vec3 uMk, uMg; uniform float uPbV;\n"
        /* uVx 1 = 꼭짓점마다 빛 (CPU 의 꼭짓점 빛과 같은 식 · 화소마다 계산하지 않아 GPU 비용 작음) — 광원 오브젝트 ·
         * 거울 속 금속이 있을 때 */
        "vec3 vtxL(vec3 n, vec3 w) { vec3 lc = vec3(0.0); for (int k = 0; k < 16; k++) { "
        "if (k >= uLn) break; vec3 d = uLp[k].xyz - w; float dd = dot(d, d); if (dd > uLp[k].w) continue; "
        "float dl = sqrt(dd), f = dl < 1e-6 ? 1.0 : max(0.0, dot(n, d) / dl); if (f <= 0.0) continue;\n"
        "    float kk = 1.0 - dd / uLp[k].w; f *= 2.4 * uLc[k].w / (1.0 + dd / (16.0 * uLc[k].w)) * kk * kk; "
        "if (uLd[k].w > -1.5 && dl > 1e-6) { float ca = -dot(d, uLd[k].xyz) / dl, c0 = uLd[k].w; "
        "if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { "
        "float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } } lc += f * uLc[k].rgb; }\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLon) break; vec3 d = uLo[k].xyz - w; "
        "float dd = dot(d, d), dl = sqrt(dd), f = dl < 1e-9 ? 1.0 : max(0.0, dot(n, d) / dl); "
        "lc += f * uLo[k].w / (1.0 + dd / 16.0) * uLoC[k].rgb; } return lc; }\n"
        "vec3 vmtl(vec3 n, vec3 w, vec3 base) { vec3 v = normalize(w - uE), r = reflect(v, n); "
        "float t = clamp((r.y + 0.6) / 1.0, 0.0, 1.0); t = t * t * (3.0 - 2.0 * t);\n"
        "  float rl = max(0.0, dot(r, uLt)), r2 = rl * rl, r4 = r2 * r2, sp = (rl > 0.85 ? pow(rl, 60.0) "
        "* 320.0 : 0.0) + r4 * r4 * 40.0; float q = clamp((uMt.w - 0.9) / 0.1, 0.0, 1.0), "
        "ex = 300.0 + 2700.0 * q, ka = 2.5 * (1.0 + 5.0 * q), kb = 0.4 * (1.0 - 0.9 * q); "
        "vec3 lg = vec3(0.0);\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 dl = uLp[k].xyz - w; "
        "float dd = dot(dl, dl), R2 = 576.0 * uLc[k].w; if (dd > R2 || dd < 1e-10) continue; "
        "float s2 = dot(r, dl) / sqrt(dd); if (s2 <= 0.6) continue; float kk = 1.0 - dd / R2;\n"
        "    lg += uLc[k].rgb * uLc[k].w * (pow(s2, ex) * ka + pow(s2, 24.0) * kb) * kk * kk / (1.0 + dd * 0.05) * 3.0; }\n"
        "  return min(vec3(1.0), base * (1.0 - uMt.w) + uMt.rgb * (mix(uMg, uMk, t) + vec3(sp / 255.0) + lg) * uMt.w); }\n"
        "attribute vec3 iM0, iM1, iM2, iS, iP; attribute vec4 iC, iG, iU;\n"
        /* uMd 5 = 뼈가 있는 모델: iC = 팔레트 번호 4 개 · iU = 무게 · uPl = (첫 칸, 팔레트 높이) — 자리 · 법선을 옮긴
         * 뒤로는 uMd 1 과 같음 */
        "vec4 palT(float k) { k += uPl.x; float y = floor(k / 1024.0); "
        "return texture2DLod(uPal, vec2((k - y * 1024.0 + 0.5) / 1024.0, (y + 0.5) / uPl.y), 0.0); }\n"
        "varying vec4 vC; varying vec2 vT; varying vec3 vW; varying vec4 vG; varying vec3 vL; "
        "varying float vDf; varying vec3 vN; varying vec4 vB; varying vec4 vK; varying float vPx; "
        "uniform int uPx;\n"
        "void main() { vDf = 0.0; vN = vec3(0.0); vB = vec4(0.0); vK = vec4(0.0); vPx = 0.0; "
        "float iLi = 1.0; vec2 iT = vec2(0.0); mat3 M_ = uM; vec3 S_ = uMs, P_ = uMp, G_ = uGl; "
        "vec4 C_ = uCol, U_ = uUv; float K_ = uSky; if (uMd == 3) { M_ = mat3(iM0, iM1, iM2); S_ = iS; "
        "P_ = iP; C_ = iC; G_ = iG.rgb; K_ = iG.a; U_ = iU; } "
        "vec3 wp = aP, nc_ = aC.xyz * 2.0 - 1.0, nq_ = aF.xyz * 2.0 - 1.0; "
        "bool m1_ = uMd == 1 || uMd == 3 || uMd == 5;\n"
        "  if (uMd == 5) { vec4 r0 = vec4(0.0), r1 = r0, r2 = r0; for (int k = 0; k < 4; k++) { "
        "float w = iU[k], j = iC[k] * 3.0; if (w <= 0.0) continue; r0 += w * palT(j); "
        "r1 += w * palT(j + 1.0); r2 += w * palT(j + 2.0); }\n"
        "    vec4 p4 = vec4(aP, 1.0); wp = vec3(dot(r0, p4), dot(r1, p4), dot(r2, p4)); "
        "nc_ = vec3(dot(r0.xyz, nc_), dot(r1.xyz, nc_), dot(r2.xyz, nc_)); "
        "nq_ = vec3(dot(r0.xyz, nq_), dot(r1.xyz, nq_), dot(r2.xyz, nq_)); }\n"
        "  if (m1_) wp = M_ * (wp * S_) + P_;\n"
        /* uMd 4 = 먼 나무 그림 (반구 팔면체) 한 번에: 나무마다 자리 iP · (가로 배율, 세로 배율, y 회전) iS 만 받고,
         *   눈 방향 → 칸 고르기 · 판 방향 · 빛 · uv 를 셰이더가 셈
         *   uIm = (구 반지름, 가운데 높이, 칸 수, 0 = 가까운 칸 / 1 = 이웃 칸) — 두 번 그려 칸 경계에서 디더로 섞음
         *     (상태 없이 매끄럽게 넘어감) */
        "  if (uMd == 4) { vec3 c = iP + vec3(0.0, uIm.y * iS.y, 0.0); vec3 dw = normalize(uE - c); "
        "float cr = cos(iS.z), sr = sin(iS.z);\n"
        "    vec3 dm = vec3(dw.x * cr - dw.z * sr, dw.y, dw.x * sr + dw.z * cr); "
        "float ss = max(abs(dm.x) + max(dm.y, 0.0) + abs(dm.z), 1e-6); vec2 pp = dm.xz / ss;\n"
        "    vec2 g = clamp((vec2(pp.x + pp.y, pp.x - pp.y) + 1.0) * 0.5 * uIm.z - 0.5, 0.0, uIm.z - 1.0), "
        "n = clamp(floor(g + 0.5), 0.0, uIm.z - 1.0), f = g - n, cl = n; "
        "float wn = 1.0 - max(abs(f.x), abs(f.y));\n"
        "    if (uIm.w > 0.5) { vec2 sd = abs(f.x) > abs(f.y) ? vec2(sign(f.x), 0.0) : vec2(0.0, sign(f.y)); "
        "cl = clamp(n + sd, 0.0, uIm.z - 1.0); vDf = (cl.x == n.x && cl.y == n.y) ? -1.0 : -wn; } "
        "else vDf = wn > 0.999 ? 0.0 : wn;\n"
        "    vec2 cu = (cl + 0.5) / uIm.z * 2.0 - 1.0; "
        "float ex = (cu.x + cu.y) * 0.5, ez = (cu.x - cu.y) * 0.5; "
        "vec3 e = normalize(vec3(ex, max(0.0, 1.0 - abs(ex) - abs(ez)), ez));\n"
        "    vec3 up = abs(e.y) > 0.999 ? vec3(0.0, 0.0, -1.0) : vec3(0.0, 1.0, 0.0), "
        "ux = normalize(cross(up, e)), uy = normalize(cross(e, ux));\n"
        "    vec3 ew = vec3(e.x * cr + e.z * sr, e.y, -e.x * sr + e.z * cr), "
        "uxw = vec3(ux.x * cr + ux.z * sr, ux.y, -ux.x * sr + ux.z * cr), uyw = vec3(uy.x * cr + uy.z * sr, "
        "uy.y, -uy.x * sr + uy.z * cr);\n"
        "    float sh = iS.x, hw = uIm.x * sh, hh = uIm.x * max(sh, iS.y); "
        "wp = c - uyw * hh + uxw * (aP.x * hw) + uyw * (aP.y * 2.0 * hh);\n"
        "    vec3 nn = vec3(ew.x * 0.55, 0.83, ew.z * 0.55); vN = nn; "
        "iLi = min(1.3, (uAmb + (1.0 - uAmb) * max(0.0, dot(nn, uLt))) / 0.78);\n"
        "    float AT = uIm.z * 128.0; iT = vec2((cl.x * 128.0 + 0.5 + 127.0 * aT.x) / AT, (cl.y * 128.0 + 0.5 + 127.0 * aT.y) / AT); }\n"
        "  if (uMd == 2) { vN = vec3(0.0, 1.0, 0.0); float h = aF.y * uMs.x; bool tp = aT.y < 0.5; "
        "vec3 b = aP; if (tp) b.y -= h; float fd = clamp((uMs.y - length(b - uE)) / (0.25 * uMs.y), 0.0, "
        "1.0);\n"
        "    if (tp) { float hh = h * fd, sw = uMp.z * hh * (0.6 * sin(uMs.z * 1.9 + aF.x * 6.2831853) "
        "+ 0.4 * sin(uMs.z * 3.1 + aF.x * 10.681415)); "
        "wp = vec3(aP.x + uMp.x * sw, b.y + hh, aP.z + uMp.y * sw); } }\n"
        "  vec3 d = wp - uE; float cz = dot(d, uFw); "
        "gl_Position = vec4(2.0 * uFl * dot(d, uR) / uVp.x, 2.0 * uFl * dot(d, uU) / uVp.y, "
        "cz * uPj.x + uPj.y, cz); gl_Position.xy += uJt * cz; vW = wp;\n"
        "  if (m1_) { vec3 nf = normalize(M_ * (nc_ / S_)), n = nf; if (uSm > 0.5) { "
        "vec3 ns = normalize(M_ * (nq_ / S_)); n = dot(ns, nf) < 0.0 && uSm < 1.5 ? -ns : ns; }\n"
        "    float li = (uAmb + (1.0 - uAmb) * max(0.0, dot(n, uLt))) * K_; vL = vec3(li); vN = n; "
        "vC = vec4(min(C_.rgb * li + G_, vec3(1.0)), C_.a); "
        "vT = vec2(U_.x + U_.y * aT.x, U_.z + U_.w * aT.y); vG = vec4(0.0); if (uPbV > 0.5) { vPx = 3.0; "
        "vN = n; vB = C_; vK = vec4(G_, K_); } else if (uVx > 0) { "
        "vec3 c = min(C_.rgb * (vec3(li) + vtxL(n, wp)) + G_, vec3(1.0)); "
        "if (uMt.w > 0.0) c = vmtl(n, wp, c); vC = vec4(c, C_.a); } "
        "else if (uPx > 0 || uMt.w > 0.0 || uLon > 0) { vPx = 1.0; vN = n; vB = C_; vK = vec4(G_, K_); } }\n"
        "  else if (uMd == 4) { vL = vec3(iLi); vC = vec4(min(vec3(iLi) * uCol.rgb, vec3(1.0)), uCol.a); vT = iT; vG = vec4(0.0); }\n"
        "  else { vL = aC.rgb; vC = vec4(min(aC.rgb * uCol.rgb, vec3(1.0)), uCol.a); vT = aT; "
        "vG = uMd == 2 ? vec4(0.0) : vec4(aF.rgb * aF.a, aF.a); if (uPx > 0) { vPx = 2.0; vB = uCol; } } }\n";
    char *fs1 = jb_alloc(strlen(FSH1) + strlen(FS) + strlen(SHG) + strlen(GIG) + strlen(GIG1) + strlen(FSM1) + 1),
         *fs2 = jb_alloc(strlen(FSH2) + strlen(FS) + strlen(SHG) + strlen(GIG) + strlen(FSM2) + 1);
    strcpy(fs1, FSH1);
    strcat(fs1, FS);
    strcat(fs1, SHG);
    strcat(fs1, GIG);
    strcat(fs1, GIG1);
    strcat(fs1, FSM1);
    strcpy(fs2, FSH2);
    strcat(fs2, FS);
    strcat(fs2, SHG);
    strcat(fs2, GIG);
    strcat(fs2, FSM2);
    GLuint v = glSh(GL_VERTEX_SHADER, VS), f = v ? glSh(GL_FRAGMENT_SHADER, fs1) : 0;
    if (!f) return 0;
    glProg = G.CreateProgram();
    G.AttachShader(glProg, v);
    G.AttachShader(glProg, f);
    G.BindAttribLocation(glProg, GLA_P, "aP");
    G.BindAttribLocation(glProg, GLA_C, "aC");
    G.BindAttribLocation(glProg, GLA_T, "aT");
    G.BindAttribLocation(glProg, GLA_F, "aF");
    G.BindAttribLocation(glProg, GLA_W, "aW");
    G.LinkProgram(glProg);
    GLint ok = 0;
    G.GetProgramiv(glProg, GL_LINK_STATUS, &ok);
    if (!ok) {
        rt_sys("GLManager: 셰이더를 잇지 못해 원래 그리기로 그립니다");
        return 0;
    }
    /* 붙박이 지형 · 모델 프로그램 (안 되면 매 프레임 넣는 원래 길) */
    glVS2 = VS2;
    glFS2 = fs2;
    glProgA = glProg2 = rtProgMk(0);
    free(fs1);
    glUbm = G.GetUniformLocation(glProg, "uBm");
    glUbd = G.GetUniformLocation(glProg, "uBd");
    glUbv = G.GetUniformLocation(glProg, "uBv");
    *(void **)&glBlendEq = SDL_GL_GetProcAddress("glBlendEquation");
    glUdf = G.GetUniformLocation(glProg, "uDf");
    glUvp = G.GetUniformLocation(glProg, "uVp");
    glUpj = G.GetUniformLocation(glProg, "uPj");
    glUtex = G.GetUniformLocation(glProg, "uTex");
    glUts = G.GetUniformLocation(glProg, "uTs");
    glUtz = G.GetUniformLocation(glProg, "uTz");
    glUwn = G.GetUniformLocation(glProg, "uWn");
    glUwu = G.GetUniformLocation(glProg, "uWu");
    glUeye = G.GetUniformLocation(glProg, "uEye");
    glUwb = G.GetUniformLocation(glProg, "uWb");
    glUwl = G.GetUniformLocation(glProg, "uWl");
    glUwc = G.GetUniformLocation(glProg, "uWc");
    glUrtm = G.GetUniformLocation(glProg, "uRtM");
    glUrtd = G.GetUniformLocation(glProg, "uRtD");
    glUrtv = G.GetUniformLocation(glProg, "uRtV");
    GLint pv;
    G.GetIntegerv(GL_CURRENT_PROGRAM, &pv);
    G.UseProgram(glProg);
    G.Uniform1i(G.GetUniformLocation(glProg, "uS"), 0);
    G.Uniform1i(glUrtd, 3);
    G.Uniform1i(glUrtm, 0);
    G.UseProgram((GLuint)pv);
    G.GenBuffers(1, &glVbo);
    {
        *(void **)&G.VertexAttribDivisor = SDL_GL_GetProcAddress("glVertexAttribDivisor");
        if (!G.VertexAttribDivisor)
            *(void **)&G.VertexAttribDivisor = SDL_GL_GetProcAddress("glVertexAttribDivisorARB");
        *(void **)&G.DrawArraysInstanced = SDL_GL_GetProcAddress("glDrawArraysInstanced");
        if (!G.DrawArraysInstanced)
            *(void **)&G.DrawArraysInstanced = SDL_GL_GetProcAddress("glDrawArraysInstancedARB");
        /* 같은 모델 여럿 = 한 번에 */
        GLint mx = 0;
        G.GetIntegerv(0x8869 /* GL_MAX_VERTEX_ATTRIBS */, &mx);
        glInsOK = glProg2 && G.VertexAttribDivisor && G.DrawArraysInstanced && mx >= 16 && !getenv("JDH_NOINST");
        if (glInsOK) G.GenBuffers(1, &glIns);
    }
    /* 비스듬한 땅 · 풀 텍스쳐를 덜 뭉개지게 (있으면 8 배) */
    {
        const char *ex = (const char *)G.GetString(GL_EXTENSIONS);
        glAniso = 0;
        if (ex && strstr(ex, "GL_EXT_texture_filter_anisotropic")) {
            GLint mx = 0;
            G.GetIntegerv(0x84FF, &mx);
            glAniso = mx >= 8 ? 8 : (float)mx;
        }
        {
            const char *e = getenv("JDH_ANISO");
            if (e) glAniso = (float)atof(e);
        } /* 측정용: 비등방 필터 단계 */
    }
    rt_sys("GLManager: 3D 를 GPU 로 그립니다 (OpenGL %s · %s)", ver, (const char *)G.GetString(GL_RENDERER));
    return 1;
}
