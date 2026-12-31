/* r03d_glass.c — 사실적 투명 (GL)
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

typedef struct {
    float x, y, z;
    Uint8 c[4];
    float u, v;
    Uint8 f[4];
    float wx, wy, wz;
} GLV;

/* T3B (층 → 먼 것부터 정렬된 T3O 차례) 를 GL 로: 층이 바뀌면 깊이를 지움 (바닥 층은 원래처럼 그 위의 것보다 먼저) ·
 * 불투명은 깊이를 씀 · 반투명은 깊이 검사만 */
/* opx.setRealTransp — GL: 투명체 앞면 (법선 · 깊이 · 색) 을 따로 그린 판 + 앞면 · 뒷면 깊이 합 (32 비트 실수 판 ·
 *   더하기) → 장면 색 · 깊이를 베낀 텍스쳐와 합성
 *   반투명 (보통) 은 투명체 앞면 뒤 / 앞으로 나눠 합성 전 / 후에 그림 (셰이더 uRtM) · 안 되면 (FBO · 실수 텍스쳐
 *     없음) 보통 반투명 */
typedef struct {
    float x, y, z;
    Uint8 c[4];
    float n[4];
    Uint8 b[4];
    float sd;
} RTV;

static struct {
    void(APIENTRY *GenFramebuffers)(GLsizei, GLuint *);
    void(APIENTRY *BindFramebuffer)(GLenum, GLuint);
    void(APIENTRY *FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
    GLenum(APIENTRY *CheckFramebufferStatus)(GLenum);
    void(APIENTRY *GenTextures)(GLsizei, GLuint *);
    void(APIENTRY *DeleteTextures)(GLsizei, const GLuint *);
    void(APIENTRY *CopyTexSubImage2D)(GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei);
    void(APIENTRY *ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
    GLenum(APIENTRY *GetError)(void);
    void(APIENTRY *GetFloatv)(GLenum, GLfloat *);
    void(APIENTRY *ColorMask)(GLboolean, GLboolean, GLboolean, GLboolean);
    /* (최적화) 여러 판에 한 번에 (없으면 예전처럼 네 번) */
    void(APIENTRY *DrawBuffers)(GLsizei, const GLenum *);
    void(APIENTRY *Scissor)(GLint, GLint, GLsizei, GLsizei);
} GX;

static int RTG = -1, rtMRT = -1;
static GLuint rtFbo, rtT[12], rtPF, rtPF4, rtPT, rtPC, rtVb, rtQb, rtHZ, rtPH;
static int rtHW, rtHH,
    rtHon = -1; /* (최적화) HZ = 8×8 칸마다 둘레 ±8 화소의 가장 가까운 깊이 — 빈 칸은 빛을 크게 건너뜀 (그림은 같음) */
static int rtW, rtH, rtNM_, rtNG_, rtBB[4];
/* rtBB = 유리 · 금속이 차지하는 화면 칸 (GL 아래쪽 원점 · x0 y0 x1 y1) — 합성은 이 칸만 */ /* rtNG_ = 유리 (금속 아닌) 앞면 삼각형 수 — 0 이면 두께 · 뒷면 판을 건너뜀 */
static GLint rtUf[4], rtUt[3], rtUc[8], rtUr[4], rtUl[2];

/* MN · MB = 맨 앞 금속 (유리에 가려져도) */
enum { RT_FN, RT_FC, RT_FB, RT_FD, RT_TH, RT_SC, RT_SD, RT_MN, RT_MB, RT_MC, RT_BN, RT_FX };

/* BN = 맨 앞 뒷면 (방향 · 깊이) · FX = 앞면 굴절률 */ /* MC = 맨 앞 금속의 반사까지 끝난 색 (유리 너머로 비칠 때 그대로) */

static GLuint rtProg0(const char *vs, const char *fs, int quad);

static GLuint rtProg(const char *vs, const char *fs, int quad) {
    double t0 = perf_now();
    GLuint p = rtProg0(vs, fs, quad);
    SHMS += perf_now() - t0;
    SHN++;
    return p;
}

static GLuint rtProg0(const char *vs, const char *fs, int quad) {
    GLuint v = glSh(GL_VERTEX_SHADER, vs), f = v ? glSh(GL_FRAGMENT_SHADER, fs) : 0;
    if (!f) return 0;
    GLuint p = G.CreateProgram();
    G.AttachShader(p, v);
    G.AttachShader(p, f);
    if (quad) G.BindAttribLocation(p, 1, "aQ");
    else {
        G.BindAttribLocation(p, 1, "aP");
        G.BindAttribLocation(p, 6, "aC");
        G.BindAttribLocation(p, 7, "aN");
        G.BindAttribLocation(p, 11, "aB");
        G.BindAttribLocation(p, 12, "aS");
    }
    G.LinkProgram(p);
    GLint ok = 0;
    G.GetProgramiv(p, GL_LINK_STATUS, &ok);
    return ok ? p : 0;
}

static int rtGLInit(void) {
    if (RTG >= 0) return RTG;
    RTG = 0;
    if (getenv("JDH_NORTGL")) return 0;
#define GXP(n) \
    if (!(*(void **)&GX.n = SDL_GL_GetProcAddress("gl" #n))) return 0;
    GXP(GenFramebuffers)
    GXP(BindFramebuffer)
    GXP(FramebufferTexture2D)
    GXP(CheckFramebufferStatus)
    GXP(GenTextures)
    GXP(DeleteTextures) GXP(CopyTexSubImage2D) GXP(ClearColor) GXP(GetError) GXP(GetFloatv) GXP(ColorMask)
#undef GXP
        static const char *VS =
            "#version 120\nattribute vec3 aP; attribute vec4 aC; attribute vec4 aN; attribute vec4 aB; "
            "attribute float aS; uniform vec2 uVp, uJt; uniform vec4 uPj; varying vec4 vC, vN, vB; "
            "varying float vZ, vS;\n"
            "void main() { float z = aP.z; gl_Position = vec4((aP.x * uPj.z / uVp.x * 2.0 - 1.0) * z, "
            "(1.0 - aP.y * uPj.w / uVp.y * 2.0) * z, z * uPj.x + uPj.y, z); gl_Position.xy += uJt * z; vC = aC; "
            "vN = aN; vB = aB; vZ = z; vS = aS; }\n";
    static const char *FSF =
        "#version 120\nvarying vec4 vC, vN, vB; varying float vZ, vS; uniform int uM;\n"
        "void main() { if (uM == 0) gl_FragColor = vec4(vN.x, vN.y, vZ, vN.w); "
        "else if (uM == 1) gl_FragColor = vC; else if (uM == 3) gl_FragColor = vec4(abs(vS), 0.0, 0.0, 1.0); "
        "else gl_FragColor = vB; }\n";
    static const char *FSF4 = "#version 120\nvarying vec4 vC, vN, vB; varying float vZ, vS;\n"
                              "void main() { gl_FragData[0] = vec4(vN.x, vN.y, vZ, vN.w); gl_FragData[1] = vC; "
                              "gl_FragData[2] = vB; gl_FragData[3] = vec4(abs(vS), 0.0, 0.0, 1.0); }\n";
    static const char *FST =
        "#version 120\nvarying vec4 vC, vN, vB; varying float vZ, vS; uniform sampler2D uSD; uniform vec2 uVp2;\n"
        "void main() { if (vN.w < 0.0) discard; float d = texture2D(uSD, gl_FragCoord.xy / uVp2).r; "
        "if (gl_FragCoord.z > d + 1e-6) discard; "
        "gl_FragColor = vec4(vS > 0.0 ? -vZ : vZ, vS > 0.0 ? 1.0 : -1.0, 0.0, 0.0); }\n";
    static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
    static const char *FSC =
        "#version 120\nuniform sampler2D uSC, uSD, uTH, uFN, uFC, uFB, uMR, uMN, uMB, uMC, uBN, uFX, uHZ; "
        "uniform float uMRo, uPh; uniform vec3 uHS; uniform vec2 uVp; uniform vec2 uAB; "
        "uniform float uF, uTr; uniform vec3 uUp, uLc, uSk, uGr; uniform int uLn; uniform vec4 uLq[16];\n"
        "float lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n"
        "vec4 tFN(vec2 p) { return uPh > 0.5 ? texture2D(uMN, p) : texture2D(uFN, p); } vec4 tFC(vec2 p) { "
        "return uPh > 0.5 ? texture2D(uMB, p) : texture2D(uFC, p); } vec4 tFB(vec2 p) { "
        "return uPh > 0.5 ? texture2D(uMB, p) : texture2D(uFB, p); }\n"
        "vec3 colAt(vec2 p) { vec3 c = texture2D(uSC, p).rgb; vec4 fs = texture2D(uMN, p); "
        "float zq = lz(texture2D(uSD, p).r); "
        "if (fs.z > 0.0 && fs.z < zq + fs.z * 0.02) c = texture2D(uMC, p).rgb; return c; }\n"
        "float trc(vec3 d, vec3 Pf, vec3 n, float eta, float op, float th, float z0, out vec2 su, "
        "out vec3 od) { su = vec2(-1.0); vec2 su0 = (uVp * 0.5 + uF * Pf.xy / Pf.z) / uVp; bool beh = false; "
        /* 실제 앞면 · 뒷면 방향으로 꺾고 (못 나가면 안에서 튕김) 장면까지 따라감 · 1 닿음 0 못 닿음 −1 갇힘 */
        "vec3 t1 = refract(d, n, 1.0 / eta), P0 = Pf; od = t1;\n"
        " if (op <= 0.0) { bool ok = false; for (int b = 0; b < 4; b++) { if (ok) break; "
        "bool toB = t1.z >= 0.0; float L = max(th, z0 * 0.002); vec3 nb = vec3(0.0, 0.0, -1.0); "
        "bool got = false;\n"
        "  for (int it = 0; it < 3; it++) { vec3 Q = P0 + t1 * L; if (Q.z < 0.05) break; "
        "vec2 sp = (uVp * 0.5 + uF * Q.xy / Q.z) / uVp; "
        "if (sp.x < 0.0 || sp.y < 0.0 || sp.x > 1.0 || sp.y > 1.0) break; "
        "vec4 s4 = toB ? texture2D(uBN, sp) : texture2D(uFN, sp); if (s4.z <= 0.0) break;\n"
        "   vec3 V = vec3((sp * uVp - uVp * 0.5) / uF, 1.0) * s4.z; "
        "nb = normalize(vec3(s4.xy, -sqrt(max(0.0, 1.0 - dot(s4.xy, s4.xy))))); got = true; "
        "float dn = dot(t1, nb); if (abs(dn) < 1e-3) break; L = clamp(dot(V - P0, nb) / dn, 0.0, z0 * 3.0); "
        "}\n"
        "  { float Le = got ? L : min(th, z0 * 3.0); for (int q = 1; q <= 8; q++) { "
        "vec3 Qq = P0 + t1 * (Le * float(q) / 8.0); if (Qq.z < 0.05) break; "
        "vec2 sq = (uVp * 0.5 + uF * Qq.xy / Qq.z) / uVp; "
        "if (sq.x < 0.0 || sq.y < 0.0 || sq.x > 1.0 || sq.y > 1.0) break; "
        "if (Qq.z >= lz(texture2D(uSD, sq).r)) { su = sq; od = t1; return 1.0; } } }     if (!got) { "
        "if (b == 0) P0 += t1 * min(th, z0 * 3.0); ok = true; break; } P0 += t1 * L; "
        "vec3 N = dot(t1, nb) > 0.0 ? -nb : nb; vec3 t2 = refract(t1, N, eta); if (dot(t2, t2) > 1e-6) { "
        "t1 = t2; ok = true; } else t1 = reflect(t1, N); }\n"
        "  if (!ok) return -1.0; }\n"
        " od = t1; float sA = 0.0, sB = -1.0, st = 0.0, ds = z0 * 0.01; "
        "vec2 lp = uVp * 0.5 + uF * P0.xy / P0.z; { float h = z0 * 0.01; vec3 Qh = P0 + t1 * h; "
        "if (Qh.z > 0.05) { vec2 fh = uVp * 0.5 + uF * Qh.xy / Qh.z; "
        "float m0 = (abs(fh.x - lp.x) + abs(fh.y - lp.y)) / h; "
        "if (m0 > 1e-6) ds = clamp(2.0 / m0, z0 * 1e-4, z0 * 2.0); } }\n"
        " for (int it = 0; it < 400; it++) { "
        "if (uHS.z > 0.5 && lp.x >= 0.0 && lp.y >= 0.0 && lp.x <= uVp.x && lp.y <= uVp.y) { "
        "float tm = texture2D(uHZ, (floor(lp / 8.0) + 0.5) / uHS.xy).r; float st2 = st, ds2 = ds; "
        "vec2 lp2 = lp; for (int k = 0; k < 8; k++) { float tn = st2 + ds2; vec3 Qs = P0 + t1 * tn; "
        "if (Qs.z < 0.05) break; vec2 fs = uVp * 0.5 + uF * Qs.xy / Qs.z; "
        "float ms = abs(fs.x - lp2.x) + abs(fs.y - lp2.y); if (ms > 3.0 && ds2 > z0 * 1e-4) { ds2 *= 0.5; "
        "continue; } if (fs.x < 0.0 || fs.y < 0.0 || fs.x > uVp.x || fs.y > uVp.y || abs(fs.x - lp.x) "
        "> 8.0 || abs(fs.y - lp.y) > 8.0 || Qs.z >= tm) break; st2 = tn; lp2 = fs; "
        "if (ms < 1.5) ds2 *= min(2.0, 2.2 / max(ms, 0.05)); if (st2 > z0 * 200.0) break; } if (st2 > st) { "
        "st = st2; lp = lp2; ds = ds2; su = lp / uVp; sA = st; continue; } }\n"
        "  float tn = st + ds; vec3 Qk = P0 + t1 * tn; if (Qk.z < 0.05) break; "
        "vec2 fp = uVp * 0.5 + uF * Qk.xy / Qk.z; float mv = abs(fp.x - lp.x) + abs(fp.y - lp.y); "
        "if (mv > 3.0 && ds > z0 * 1e-4) { ds *= 0.5; continue; }\n"
        "  if (fp.x < 0.0 || fp.y < 0.0 || fp.x > uVp.x || fp.y > uVp.y) break; st = tn; lp = fp; "
        "su = fp / uVp; float zs = lz(texture2D(uSD, su).r), dz = Qk.z - zs; if (dz >= 0.0) { "
        "if (dz <= max(abs(t1.z) * ds * 2.0 + z0 * 0.002, zs * 0.06)) { sB = st; break; } beh = true; } "
        "sA = st; if (mv < 1.5) ds *= min(2.0, 2.2 / max(mv, 0.05)); if (st > z0 * 200.0) break; }\n"
        " if (sB > 0.0) { for (int k = 0; k < 6; k++) { float sm = (sA + sB) * 0.5; vec3 Qm = P0 + t1 * sm; "
        "vec2 sk = (uVp * 0.5 + uF * Qm.xy / Qm.z) / uVp; if (Qm.z >= lz(texture2D(uSD, sk).r)) { sB = sm; "
        "su = sk; } else sA = sm; } } if (sB <= 0.0 && beh) { su = su0; return 1.0; } "
        "return sB > 0.0 ? 1.0 : 0.0; }\n"
        "vec3 c4(vec2 p, float fr) { vec2 o = vec2(max(fr * 0.5, 0.5)) / uVp; "
        "return 0.25 * (colAt(p + o) + colAt(p - o) + colAt(p + vec2(o.x, -o.y)) + colAt(p + vec2(-o.x, "
        "o.y))); }\n" /* (최적화) 색 갈라짐 = 네 곳 평균의 차이만 (색마다 16 곳을 다시 섞지 않음) */
        "vec3 smp(vec2 su, float fr, float z0, vec3 dflt) { "
        "if (su.x < 0.0 || su.y < 0.0 || su.x > 1.0 || su.y > 1.0 || lz(texture2D(uSD, su).r) <= z0) "
        /* 둘레를 폭 fr 만큼 섞음 · 둘레보다 훨씬 밝은 반짝임은 그대로 */
        "return dflt; vec3 c = colAt(su); vec3 ac = vec3(0.0); float aw = 0.0;\n"
        " if (fr <= 0.6) return c; for (int j = 0; j < 16; j++) { "
        "vec2 p2 = su + (vec2(float(j - (j / 4) * 4), float(j / 4)) - 1.5) * (fr * 0.6667) / uVp; "
        "if (p2.x < 0.0 || p2.y < 0.0 || p2.x > 1.0 || p2.y > 1.0 || lz(texture2D(uSD, p2).r) <= z0) "
        "continue; ac += colAt(p2); aw += 1.0; }\n"
        " if (aw > 0.0) { vec3 bl = ac / aw; "
        "c = mix(c, bl, min(1.0, fr - 0.6) * (1.0 - smoothstep(0.15, 0.35, dot(c - bl, vec3(0.3, 0.59, "
        /* 비칠 곳이 금속이면 반사 · 반짝임까지 끝난 색 */
        "0.11))) * smoothstep(0.75, 0.95, dot(c, vec3(0.3, 0.59, 0.11))))); } return c; }\n"
        "void main() { vec2 px = gl_FragCoord.xy, uv = px / uVp; vec4 fn = tFN(uv); "
        "if (fn.z <= 0.0 || (uPh > 0.5 && fn.w >= 0.0)) discard; "
        "float z0 = fn.z, zs = lz(texture2D(uSD, uv).r); if (z0 > zs * 1.0001) discard; "
        "if (uPh < 0.5 && fn.w < 0.0) { vec4 fm0 = texture2D(uMN, uv); if (abs(fm0.z - z0) < z0 * 1e-3) { "
        "vec4 mc0 = texture2D(uMC, uv); if (mc0.a > 0.75) { gl_FragColor = vec4(mc0.rgb, 1.0); return; } } }\n"
        " vec4 t4 = texture2D(uTH, uv); float th = t4.r; float op = floor(t4.g + 0.5); if (op > 0.0) th += op * zs; th = max(th, 0.0);\n"
        " vec2 nn = vec2(0.0); float k = 0.0; for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; "
        "dx++) { vec4 q = tFN((px + vec2(float(dx), float(dy))) / uVp); "
        "if (q.z > 0.0 && abs(q.z - z0) < z0 * 0.05) { nn += q.xy; k += 1.0; } }\n"
        " nn /= max(k, 1.0); vec3 n = vec3(nn, -sqrt(max(0.0, 1.0 - dot(nn, nn)))); n = normalize(n);\n"
        " vec3 v = vec3((px.x - uVp.x * 0.5) / uF, (px.y - uVp.y * 0.5) / uF, 1.0); "
        "float ct = abs(dot(n, v)) / length(v), e = 1.0 - ct, sch = 0.1 + 0.9 * e * e * e * e;\n"
        " vec4 S = tFC(uv), B = tFB(uv); float sg = fn.w, a0 = B.a; "
        "float Fv = a0 < 0.999 ? max(0.0, (S.a - a0) / (1.0 - a0)) : 0.0, F = min(1.0, max(Fv, sch));\n"
        " vec3 bg = texture2D(uSC, uv).rgb; float trap = 0.0;\n"
        " if (uPh < 0.5) { float eta = texture2D(uFX, uv).r; if (eta < 0.5) eta = 1.4; "
        "float dsp = (eta - 1.0) * 0.03; vec3 dI = v / length(v), P0 = v * z0, od, o2; vec2 su, sur, sub; "
        "float hz = B.a;\n" /* 색마다 굴절률 조금 다르게 (색 갈라짐) · 눈동자 가장자리에서 본 것과의 차이 = 흐림 */
        "  float rg = trc(dI, P0, n, eta, op, th, z0, su, od); vec2 mv = su - uv; "
        "float kd = dsp / max(eta - 1.0, 0.05); sur = su - mv * kd; sub = su + mv * kd;\n"
        "  float coc = rg > 0.5 ? length(mv * uVp) * 0.03 : 0.0;\n"
        "  { vec2 d1 = (sur - su) * uVp, d2 = (sub - su) * uVp; "
        "if (length(d1) > 3.0) sur = su + d1 * (3.0 / length(d1)) / uVp; "
        "if (length(d2) > 3.0) sub = su + d2 * (3.0 / length(d2)) / uVp; }\n"
        "  vec2 spx = su * uVp; float la = length(dFdx(spx)), lb = length(dFdy(spx)), "
        "fr = max(min(max(0.5 * max(la, lb), coc * hz * 3.0), 24.0), 3.0 * hz);\n"
        "  if (rg < -0.5) trap = 1.0; else if (rg < 0.5) { float ue = dot(od, uUp); "
        "bg = min(vec3(1.0), (mix(uGr, uSk, smoothstep(0.0, 1.0, clamp(ue + 0.6, 0.0, 1.0))) "
        "+ pow(1.0 - abs(ue), 3.0) * 0.35) * 0.6); } else if (su.x >= 0.0) { vec3 cg = smp(su, fr, z0, bg); "
        "vec3 c0 = c4(su, fr); float kf = 1.0 - smoothstep(3.0, 10.0, max(la, lb)); "
        "bg = clamp(vec3(cg.r + (c4(sur, fr).r - c0.r) * kf, cg.g, cg.b + (c4(sub, fr).b - c0.b) * kf), 0.0, "
        "1.0); } }\n"
        /* 비친 곳이 금속이면 반사까지 끝난 색 */
        " vec3 dd = v / length(v), rr = reflect(dd, n); "
        "float upr = dot(rr, uUp), tt = smoothstep(0.0, 1.0, clamp((upr + 0.6) / 1.0, 0.0, 1.0)), "
        "hz = pow(1.0 - abs(upr), 3.0) * 0.35;\n"
        " float spd = max(dot(rr, uLc), 0.0), spc = pow(spd, 200.0) * 2.5 + pow(spd, 12.0) * 0.35; "
        "vec3 Rc = mix(uGr, uSk, tt) + hz; vec3 P0 = v * z0; float hit = 0.0, hitM = 0.0; "
        "vec3 hc = vec3(0.0);\n"
        " float sp0 = 0.0; for (int k2 = 1; k2 <= 24; k2++) { "
        "if (rr.z <= -0.95 || (sg < -1.5 && uMRo > 0.5)) break; float st = z0 * 0.03 * pow(float(k2), 1.35); "
        "vec3 Q = P0 + rr * st; if (Q.z < 0.05) break; "
        "vec2 sp2 = vec2(uVp.x * 0.5 + uF * Q.x / Q.z, uVp.y * 0.5 + uF * Q.y / Q.z);\n"
        "   if (sp2.x < 0.0 || sp2.y < 0.0 || sp2.x >= uVp.x || sp2.y >= uVp.y) break; float zq = lz(texture2D(uSD, sp2 / uVp).r);\n"
        "   if (Q.z > zq) { float lo = sp0, hi = st; for (int b = 0; b < 6; b++) { "
        "float md = (lo + hi) * 0.5; vec3 Qm = P0 + rr * md; if (Qm.z < 0.05) { lo = md; continue; } "
        "vec2 sm = vec2(uVp.x * 0.5 + uF * Qm.x / Qm.z, uVp.y * 0.5 + uF * Qm.y / Qm.z); "
        "if (Qm.z > lz(texture2D(uSD, sm / uVp).r)) hi = md; else lo = md; }\n"
        "     Q = P0 + rr * hi; sp2 = vec2(uVp.x * 0.5 + uF * Q.x / Q.z, uVp.y * 0.5 + uF * Q.y / Q.z); "
        "zq = lz(texture2D(uSD, sp2 / uVp).r); if (Q.z - zq < (st - sp0) * 0.35 + z0 * 0.06) { "
        "vec4 h4 = texture2D(uSC, sp2 / uVp); if (h4.a < 0.25) break; { vec4 fm = texture2D(uMN, sp2 / uVp); "
        "if (fm.z > 0.0 && abs(fm.z - zq) < fm.z * 0.02) { hitM = 1.0; "
        "if (uPh < 0.5) h4 = vec4(texture2D(uMC, sp2 / uVp).rgb, 1.0); } }\n"
        "     float ed = min(min(sp2.x, uVp.x - 1.0 - sp2.x), min(sp2.y, uVp.y - 1.0 - sp2.y)) / 40.0; "
        "hit = min(1.0, ed) * clamp(float(24 - k2) / 6.0, 0.0, 1.0); hc = h4.rgb / max(h4.a, 1e-3); break; } "
        "} sp0 = st; }\n"
        " vec3 lg = vec3(0.0); for (int li = 0; li < 8; li++) { if (li >= uLn) break; "
        "vec4 a = uLq[li * 2], b2 = uLq[li * 2 + 1]; vec3 dl3 = a.xyz - P0; float dd = dot(dl3, dl3); "
        "if (dd > a.w || dd < 1e-8) continue; float s2 = dot(rr, dl3) / sqrt(dd); if (s2 <= 0.0) continue; "
        "float kk = 1.0 - dd / a.w; lg += b2.rgb * (pow(s2, 900.0) * 90.0 + pow(s2, 90.0) * 0.9) "
        "* kk * kk / (1.0 + dd * 0.05); }\n"
        " if (sg < 0.0) { vec3 Rm = min(vec3(20.0), Rc * 0.5 * (1.0 - hit) + hc * hit + spc + lg); "
        "if (sg < -1.5 && uMRo > 0.5) Rm = texture2D(uMR, uv).rgb + spc + lg; "
        "gl_FragColor = vec4(min(vec3(1.0), mix(texture2D(uSC, uv).rgb, B.rgb * Rm, a0)), "
        "uPh > 0.5 && hitM > 0.5 ? 0.5 : 1.0); return; }\n"
        " Rc = min(vec3(20.0), (Rc * (1.0 - hit) + hc * hit) * 0.7 + S.rgb * 0.3 + spc + lg); if (trap > 0.5) bg = Rc * 0.8;\n"
        " float tr = max(uTr, 0.02), sk = 0.15 + 0.85 * (1.0 - tr), sa = sg * 0.125 / tr, T = exp(-sa * th), "
        "mx = max(B.r, max(B.g, B.b)); vec3 h = mx > 1e-4 ? B.rgb / mx : vec3(1.0); "
        "vec3 Tc = exp(-sa * th * (0.4 + 1.2 * (1.0 - h))); vec3 R = Rc;\n"
        " gl_FragColor = vec4((1.0 - F) * (bg * Tc + B.rgb * (1.0 - T) * sk) "
        /* 닫힌 유리: 겉면 코팅처럼 반사를 조금 더 (렌즈 · 구슬에서도 반사가 보이게) */
        "+ F * R + (op > 0.0 ? 0.0 : 0.08 * clamp(1.0 - th / 0.2, 0.0, 1.0)) * R, 1.0); }\n";
    rtPF = rtProg(VS, FSF, 0);
    *(void **)&GX.DrawBuffers = SDL_GL_GetProcAddress("glDrawBuffers");
    *(void **)&GX.Scissor = SDL_GL_GetProcAddress("glScissor");
    rtPF4 = GX.DrawBuffers && !getenv("JDH_NOMRT") ? rtProg(VS, FSF4, 0) : 0;
    rtPT = rtProg(VS, FST, 0);
    rtPC = rtProg(VSQ, FSC, 1);
    {
        static const char *FSH =
            "#version 120\nuniform sampler2D uSD; uniform vec2 uVp, uAB;\nfloat lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n"
            "void main() { vec2 o = floor(gl_FragCoord.xy) * 8.0 - 8.0; float m = 1e30; for (int y = 0; y < 24; "
            "y++) for (int x = 0; x < 24; x++) { vec2 p = o + vec2(float(x), float(y)) + 0.5; "
            "if (p.x < 0.0 || p.y < 0.0 || p.x > uVp.x || p.y > uVp.y) continue; "
            "float d = texture2D(uSD, p / uVp).r; m = min(m, lz(d)); } gl_FragColor = vec4(m, 0.0, 0.0, 1.0); }\n";
        rtPH = getenv("JDH_HIZ") ? rtProg(VSQ, FSH, 1) : 0;
        /* 기본 끔 — 사용자 PC 에서 켜면 느렸음 (JDH_HIZ=1 = 켬) */ /* 건너뛸 때도 원래 걸음을 그대로 흉내 냄 (깊이 읽기만 생략 · 결과 같음) */
    }
    if (!rtPF || !rtPT || !rtPC) {
        rt_sys("GLManager: 사실적 투명 셰이더를 만들지 못해 보통 반투명으로 그립니다");
        return 0;
    }
    const char *nf[2] = {"uVp", "uPj"};
    for (int i = 0; i < 2; i++) {
        rtUf[i] = G.GetUniformLocation(rtPF, nf[i]);
        rtUt[i] = G.GetUniformLocation(rtPT, nf[i]);
    }
    rtUf[2] = G.GetUniformLocation(rtPF, "uM");
    rtUt[2] = G.GetUniformLocation(rtPT, "uVp2");
    rtUf[3] = G.GetUniformLocation(rtPC, "uTr");
    rtUr[0] = G.GetUniformLocation(rtPC, "uUp");
    rtUr[1] = G.GetUniformLocation(rtPC, "uLc");
    rtUr[2] = G.GetUniformLocation(rtPC, "uSk");
    rtUr[3] = G.GetUniformLocation(rtPC, "uGr");
    rtUl[0] = G.GetUniformLocation(rtPC, "uLn");
    rtUl[1] = G.GetUniformLocation(rtPC, "uLq");
    const char *nc[8] = {"uVp", "uAB", "uF", "uSC", "uSD", "uTH", "uFN", "uFC"};
    for (int i = 0; i < 8; i++) rtUc[i] = G.GetUniformLocation(rtPC, nc[i]);
    GLint pv;
    G.GetIntegerv(GL_CURRENT_PROGRAM, &pv);
    G.UseProgram(rtPT);
    G.Uniform1i(G.GetUniformLocation(rtPT, "uSD"), 4);
    G.UseProgram(rtPC);
    for (int i = 0; i < 6; i++) {
        static const char *sn[6] = {"uSC", "uSD", "uTH", "uFN", "uFC", "uFB"};
        G.Uniform1i(G.GetUniformLocation(rtPC, sn[i]), 4 + i);
    }
    G.Uniform1i(G.GetUniformLocation(rtPC, "uMR"), 10);
    G.Uniform1i(G.GetUniformLocation(rtPC, "uMN"), 11);
    G.Uniform1i(G.GetUniformLocation(rtPC, "uMB"), 12);
    G.Uniform1i(G.GetUniformLocation(rtPC, "uMC"), 13);
    G.Uniform1i(G.GetUniformLocation(rtPC, "uBN"), 14);
    G.Uniform1i(G.GetUniformLocation(rtPC, "uFX"), 15);
    G.UseProgram((GLuint)pv);
    GX.GenFramebuffers(1, &rtFbo);
    GX.GenTextures(12, rtT);
    GX.GenTextures(1, &rtHZ);
    if (rtPH) {
        G.UseProgram(rtPH);
        G.Uniform1i(G.GetUniformLocation(rtPH, "uSD"), 4);
        G.UseProgram(rtPC);
        G.Uniform1i(G.GetUniformLocation(rtPC, "uHZ"), 3);
        G.UseProgram((GLuint)pv);
    }
    G.GenBuffers(1, &rtVb);
    G.GenBuffers(1, &rtQb);
    float q[6] = {-1, -1, 3, -1, -1, 3};
    GLint ab;
    G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &ab);
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb);
    G.BufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
    G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)ab);
    RTG = 1;
    return 1;
}

static int rtGLSize(int w, int h) { /* 판 텍스쳐 (창 크기가 바뀌면 다시) */
    static int fmH = 0;
    if (rtW == w && rtH == h && fmH == hdOn) return 1;
    fmH = hdOn;
    static const GLint IF[12] = {0x8814, GL_RGBA8, GL_RGBA8, 0x81A6,   0x8814, GL_RGBA8,
                                 0x81A6, 0x8814,   GL_RGBA8, GL_RGBA8, 0x8814, 0x8814};
    static const GLenum FM[12] = {
        GL_RGBA, GL_RGBA, GL_RGBA, GL_DEPTH_COMPONENT, GL_RGBA, GL_RGBA, GL_DEPTH_COMPONENT, GL_RGBA, GL_RGBA,
        GL_RGBA, GL_RGBA, GL_RGBA};
    static const GLenum TY[12] = {GL_FLOAT,         GL_UNSIGNED_BYTE, GL_UNSIGNED_BYTE, GL_UNSIGNED_INT,
                                  GL_FLOAT,         GL_UNSIGNED_BYTE, GL_UNSIGNED_INT,  GL_FLOAT,
                                  GL_UNSIGNED_BYTE, GL_UNSIGNED_BYTE, GL_FLOAT,         GL_FLOAT};
    G.ActiveTexture(GL_TEXTURE4);
    GLint ob;
    G.GetIntegerv(GL_TEXTURE_BINDING_2D, &ob);
    /* 비칠 색은 부드럽게 섞어 읽음 */
    for (int i = 0; i < 12; i++) {
        G.BindTexture(GL_TEXTURE_2D, rtT[i]);
        G.TexImage2D(GL_TEXTURE_2D, 0, hdOn && (i == RT_SC || i == RT_MC) ? 0x881A : IF[i], w, h, 0, FM[i], TY[i],
                     NULL);
        GLint fl = (i == RT_SC || i == RT_MC) ? GL_LINEAR : GL_NEAREST;
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fl);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fl);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (FM[i] == GL_DEPTH_COMPONENT) G.TexParameteri(GL_TEXTURE_2D, 0x884C /* COMPARE_MODE */, GL_NONE);
    }
    rtHW = (w + 7) / 8;
    rtHH = (h + 7) / 8;
    G.BindTexture(GL_TEXTURE_2D, rtHZ);
    G.TexImage2D(GL_TEXTURE_2D, 0, 0x8814, rtHW, rtHH, 0, GL_RGBA, GL_FLOAT, NULL);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    G.BindTexture(GL_TEXTURE_2D, (GLuint)ob);
    G.ActiveTexture(GL_TEXTURE0);
    GLint of;
    G.GetIntegerv(0x8CA6, &of);
    GX.BindFramebuffer(0x8D40, rtFbo);
    if (rtPH) {
        GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0);
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtHZ, 0);
        rtHon = GX.CheckFramebufferStatus(0x8D40) == 0x8CD5;
    }
    GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, rtT[RT_FD], 0);
    GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_FN], 0);
    int ok1 = GX.CheckFramebufferStatus(0x8D40) == 0x8CD5;
    GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0);
    GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_TH], 0);
    int ok2 = GX.CheckFramebufferStatus(0x8D40) == 0x8CD5;
    GX.BindFramebuffer(0x8D40, (GLuint)of);
    if (!ok1 || !ok2) {
        rt_sys("GLManager: 사실적 투명 판을 만들지 못해 보통 반투명으로 그립니다");
        RTG = 0;
        return 0;
    }
    rtW = w;
    rtH = h;
    return 1;
}

static void rtAttr(int on) {
    static const GLuint L[5] = {1, 6, 7, 11, 12};
    if (!on) {
        for (int i = 0; i < 5; i++) G.DisableVertexAttribArray(L[i]);
        return;
    }
    for (int i = 0; i < 5; i++) G.EnableVertexAttribArray(L[i]);
    G.VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(RTV), (void *)0);
    G.VertexAttribPointer(6, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RTV), (void *)offsetof(RTV, c));
    G.VertexAttribPointer(7, 4, GL_FLOAT, GL_FALSE, sizeof(RTV), (void *)offsetof(RTV, n));
    G.VertexAttribPointer(11, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RTV), (void *)offsetof(RTV, b));
    G.VertexAttribPointer(12, 1, GL_FLOAT, GL_FALSE, sizeof(RTV), (void *)offsetof(RTV, sd));
}

static int rtNF, rtNB; /* 앞면 · 뒷면 꼭짓점 수 (rtVb = 앞면 다음 뒷면) */

static int rtGLFront(int w, int h, double n, double f) { /* 0 = 이 프레임은 보통 반투명으로 */
    int nr = 0;
    for (int i = 0; i < nT3B; i++)
        if (T3B[i].rt && !RT_SKIP(&T3B[i])) nr++;
    if (!nr || !rtGLInit() || !rtGLSize(w, h)) return 0;
    static RTV *V;
    static int cap;
    if (cap < nr * 3) {
        cap = nr * 3 + 3072;
        V = jb_realloc(V, sizeof(RTV) * cap);
    }
    int k = 0;
    for (int pass = 1; pass <= 2; pass++)
        for (int i = 0; i < nT3B; i++) {
            const Tri3 *T = &T3B[i];
            if (T->rt != pass || RT_SKIP(T)) continue;
            float P[3][3];
            for (int q = 0; q < 3; q++) {
                float z = T->cz[q] > 1e-6f ? T->cz[q] : T->depth;
                P[q][0] = (T->v[q].position.x - C3W / 2) * z / C3f;
                P[q][1] = -(T->v[q].position.y - C3H / 2) * z / C3f;
                P[q][2] = z;
            }
            float a[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]},
                  b[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]};
            float nx = a[1] * b[2] - a[2] * b[1], ny = a[2] * b[0] - a[0] * b[2], nz = a[0] * b[1] - a[1] * b[0],
                  l = sqrtf(nx * nx + ny * ny + nz * nz);
            if (l < 1e-12f) l = 1;
            nx /= l;
            ny /= l;
            nz /= l;
            if (nx * P[0][0] + ny * P[0][1] + nz * P[0][2] > 0) {
                nx = -nx;
                ny = -ny;
            }
            for (int q = 0; q < 3; q++) {
                RTV *o = &V[k++];
                o->x = T->v[q].position.x;
                o->y = T->v[q].position.y;
                o->z = P[q][2];
                memcpy(o->c, &T->v[q].color, 4);
                rtVN(T, q, P[q], nx, ny, &o->n[0], &o->n[1]);
                o->n[2] = 0;
                o->n[3] = T->sg;
                o->b[0] = T->bc[0];
                o->b[1] = T->bc[1];
                o->b[2] = T->bc[2];
                o->b[3] = T->a0;
                o->sd = (pass == 1 ? 1.0f : -1.0f) * (T->ior > 0 ? T->ior : 1.4f);
            }
            if (pass == 1) rtNF = k;
        }
    rtNB = k - rtNF;
    { /* (최적화) 합성할 칸 = 앞면 삼각형들의 화면 범위 + 여유 6 화소 (그 밖은 합성 셰이더를 돌리지 않음) */
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (int q = 0; q < k; q++) {
            x0 = fminf(x0, V[q].x);
            x1 = fmaxf(x1, V[q].x);
            y0 = fminf(y0, V[q].y);
            y1 = fmaxf(y1, V[q].y);
        }
        int X0 = (int)floorf(x0) - 6, X1 = (int)ceilf(x1) + 6, Y0 = h - ((int)ceilf(y1) + 6),
            Y1 = h - ((int)floorf(y0) - 6);
        rtBB[0] = X0 < 0 ? 0 : X0;
        rtBB[1] = Y0 < 0 ? 0 : Y0;
        rtBB[2] = X1 > w ? w : X1;
        rtBB[3] = Y1 > h ? h : Y1;
        if (getenv("JDH_NORTSCISSOR") || rtBB[2] <= rtBB[0] || rtBB[3] <= rtBB[1]) {
            rtBB[0] = 0;
            rtBB[1] = 0;
            rtBB[2] = w;
            rtBB[3] = h;
        }
    }
    /* 금속 앞면을 한 번 더 (유리 뒤 금속의 반사용) */
    int m0 = k, nm = 0;
    for (int i = 0; i < nT3B; i++)
        if (T3B[i].rt == 1 && T3B[i].sg < 0 && !RT_SKIP(&T3B[i])) nm++;
    if (nm) {
        if (cap < k + nm * 3) {
            cap = k + nm * 3 + 3072;
            V = jb_realloc(V, sizeof(RTV) * cap);
        }
        for (int j = 0; j < rtNF; j += 3)
            if (V[j].n[3] < 0) {
                memcpy(&V[k], &V[j], sizeof(RTV) * 3);
                k += 3;
            }
    }
    int rtNM = k - m0;
    rtNM_ = rtNM;
    rtNG_ = rtNF / 3 - rtNM / 3;
    /* SDL 이 지우는 색을 기억하므로 되돌림 */
    GLint of;
    G.GetIntegerv(0x8CA6, &of);
    GLfloat cc[4];
    GX.GetFloatv(GL_COLOR_CLEAR_VALUE, cc);
    G.BindBuffer(GL_ARRAY_BUFFER, rtVb);
    G.BufferData(GL_ARRAY_BUFFER, sizeof(RTV) * k, V, GL_STREAM_DRAW);
    GX.BindFramebuffer(0x8D40, rtFbo);
    GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, rtT[RT_FD], 0);
    G.Viewport(0, 0, w, h);
    G.UseProgram(rtPF);
    pxJU(rtPF, 1);
    G.Uniform2f(rtUf[0], (float)w, (float)h);
    G.Uniform4f(rtUf[1], (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1);
    rtAttr(1);
    G.Disable(GL_BLEND);
    G.Disable(GL_POLYGON_OFFSET_FILL);
    G.Enable(GL_DEPTH_TEST);
    int mrtDone = 0;
    /* (최적화) 네 판 (법선 · 앞면 색 · 몸 색 · 굴절률) 을 한 번에 — 안 되는 기계면 예전처럼 네 번 */
    if (rtPF4 && rtMRT != 0) {
        static const GLenum DB4[4] = {0x8CE0, 0x8CE1, 0x8CE2, 0x8CE3};
        static const int TX4[4] = {RT_FN, RT_FC, RT_FB, RT_FX};
        for (int i = 0; i < 4; i++) GX.FramebufferTexture2D(0x8D40, 0x8CE0 + i, GL_TEXTURE_2D, rtT[TX4[i]], 0);
        GX.DrawBuffers(4, DB4);
        if (rtMRT < 0) rtMRT = GX.CheckFramebufferStatus(0x8D40) == 0x8CD5;
        if (rtMRT) {
            G.UseProgram(rtPF4);
            pxJU(rtPF4, 1);
            G.Uniform2f(G.GetUniformLocation(rtPF4, "uVp"), (float)w, (float)h);
            G.Uniform4f(G.GetUniformLocation(rtPF4, "uPj"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)),
                        1, 1);
            GX.ClearColor(0, 0, 0, 0);
            G.DepthMask(GL_TRUE);
            G.ClearDepth(1);
            G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            G.DepthFunc(GL_LESS);
            if (rtNF) G.DrawArrays(GL_TRIANGLES, 0, rtNF);
            mrtDone = 1;
            G.UseProgram(rtPF);
        }
        for (int i = 1; i < 4; i++) GX.FramebufferTexture2D(0x8D40, 0x8CE0 + i, GL_TEXTURE_2D, 0, 0);
        GX.DrawBuffers(1, DB4);
    }
    /* 0 법선 · 깊이 · 흡수 → 1 앞면 색 → 2 몸 색 · 원래 알파 → 3 굴절률 (같은 깊이 = 맨 앞 면) */
    for (int m = 0; m < 4 && !mrtDone; m++) {
        static const int TX[4] = {RT_FN, RT_FC, RT_FB, RT_FX};
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[TX[m]], 0);
        GX.ClearColor(0, 0, 0, 0);
        if (!m) {
            G.DepthMask(GL_TRUE);
            G.ClearDepth(1);
            G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            G.DepthFunc(GL_LESS);
        } else {
            G.Clear(GL_COLOR_BUFFER_BIT);
            G.DepthMask(GL_FALSE);
            G.DepthFunc(GL_LEQUAL);
        }
        G.Uniform1i(rtUf[2], m);
        if (rtNF) G.DrawArrays(GL_TRIANGLES, 0, rtNF);
    }
    /* 맨 앞 뒷면: 방향 · 깊이 (빛이 실제로 나가는 면) */
    GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_BN], 0);
    GX.ClearColor(0, 0, 0, 0);
    G.DepthMask(GL_TRUE);
    G.ClearDepth(1);
    G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    G.DepthFunc(GL_LESS);
    /* (최적화) 유리가 없으면 뒷면은 안 그림 (금속만 = 쓰지 않음) */
    G.Uniform1i(rtUf[2], 0);
    if (rtNB && rtNG_ > 0) G.DrawArrays(GL_TRIANGLES, rtNF, rtNB);
    int mrt2 = 0;
    if (rtPF4 && rtMRT == 1 && rtNM) { /* (최적화) 금속 두 판도 한 번에 */
        static const GLenum DB3[3] = {0x8CE0, 0 /* GL_NONE */, 0x8CE2};
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_MN], 0);
        GX.FramebufferTexture2D(0x8D40, 0x8CE2, GL_TEXTURE_2D, rtT[RT_MB], 0);
        GX.DrawBuffers(3, DB3);
        if (GX.CheckFramebufferStatus(0x8D40) == 0x8CD5) {
            G.UseProgram(rtPF4);
            GX.ClearColor(0, 0, 0, 0);
            G.DepthMask(GL_TRUE);
            G.ClearDepth(1);
            G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            G.DepthFunc(GL_LESS);
            G.DrawArrays(GL_TRIANGLES, m0, rtNM);
            G.UseProgram(rtPF);
            mrt2 = 1;
        }
        GX.FramebufferTexture2D(0x8D40, 0x8CE2, GL_TEXTURE_2D, 0, 0);
        GX.DrawBuffers(1, DB3);
    }
    for (int m = 0; m < 3 && !mrt2; m += 2) { /* 맨 앞 금속만: 0 법선 → MN · 2 몸 색 · 반사율 → MB */
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[m ? RT_MB : RT_MN], 0);
        GX.ClearColor(0, 0, 0, 0);
        if (!m) {
            G.DepthMask(GL_TRUE);
            G.ClearDepth(1);
            G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            G.DepthFunc(GL_LESS);
        } else {
            G.Clear(GL_COLOR_BUFFER_BIT);
            G.DepthMask(GL_FALSE);
            G.DepthFunc(GL_LEQUAL);
        }
        G.Uniform1i(rtUf[2], m);
        if (rtNM) G.DrawArrays(GL_TRIANGLES, m0, rtNM);
    }
    rtAttr(0);
    GX.BindFramebuffer(0x8D40, (GLuint)of);
    GX.ClearColor(cc[0], cc[1], cc[2], cc[3]);
    G.Viewport(0, 0, w, h);
    G.DepthMask(GL_TRUE);
    G.DepthFunc(GL_LEQUAL);
    G.Enable(GL_BLEND);
    /* 보통 반투명이 앞면 뒤 / 앞을 가름 (uRtD) */
    G.ActiveTexture(GL_TEXTURE3);
    G.BindTexture(GL_TEXTURE_2D, rtT[RT_FN]);
    G.ActiveTexture(GL_TEXTURE0);
    return 1;
}

static void rtGLComp(int w, int h, double n, double f) { /* 장면 베끼기 → 두께 → 합성 (원래 판에) */
    GLint of;
    G.GetIntegerv(0x8CA6, &of);
    GLfloat cc[4];
    GX.GetFloatv(GL_COLOR_CLEAR_VALUE, cc);
    G.ActiveTexture(GL_TEXTURE4);
    G.BindTexture(GL_TEXTURE_2D, rtT[RT_SD]);
    GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    G.ActiveTexture(GL_TEXTURE5);
    G.BindTexture(GL_TEXTURE_2D, rtT[RT_SC]);
    GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    G.ActiveTexture(GL_TEXTURE4);
    G.BindTexture(GL_TEXTURE_2D, rtT[RT_SD]);
    if (rtNG_ > 0) { /* (최적화) 유리가 없으면 두께 판을 건너뜀 (금속만 = 쓰지 않음) */
        /* 두께: 앞면 −z · 뒷면 +z (더하기) · 장면 깊이 뒤는 버림 */
        GX.BindFramebuffer(0x8D40, rtFbo);
        GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0);
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_TH], 0);
        G.Viewport(0, 0, w, h);
        GX.ClearColor(0, 0, 0, 0);
        G.Clear(GL_COLOR_BUFFER_BIT);
        G.Disable(GL_DEPTH_TEST);
        G.Enable(GL_BLEND);
        G.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
        G.UseProgram(rtPT);
        pxJU(rtPT, 1);
        G.Uniform2f(rtUt[0], (float)w, (float)h);
        G.Uniform4f(rtUt[1], (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1);
        G.Uniform2f(rtUt[2], (float)w, (float)h);
        G.BindBuffer(GL_ARRAY_BUFFER, rtVb);
        rtAttr(1);
        G.DrawArrays(GL_TRIANGLES, 0, rtNF + rtNB);
        rtAttr(0);
    }
    if (rtPH && rtHon > 0 &&
        rtNG_ > 0) { /* (최적화) 칸마다 가장 가까운 장면 깊이 (유리 너머 따라가기가 빈 칸을 건너뜀) */
        GX.BindFramebuffer(0x8D40, rtFbo);
        GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0);
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtHZ, 0);
        G.Viewport(0, 0, rtHW, rtHH);
        G.Disable(GL_BLEND);
        G.Disable(GL_DEPTH_TEST);
        G.UseProgram(rtPH);
        G.Uniform2f(G.GetUniformLocation(rtPH, "uVp"), (float)w, (float)h);
        G.Uniform2f(G.GetUniformLocation(rtPH, "uAB"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)));
        G.BindBuffer(GL_ARRAY_BUFFER, rtQb);
        G.EnableVertexAttribArray(1);
        G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
        G.DrawArrays(GL_TRIANGLES, 0, 3);
        G.DisableVertexAttribArray(1);
    }
    GX.BindFramebuffer(0x8D40, (GLuint)of);
    GX.ClearColor(cc[0], cc[1], cc[2], cc[3]);
    G.Viewport(0, 0, w, h);
    static const int TX[6] = {RT_SC, RT_SD, RT_TH, RT_FN, RT_FC, RT_FB};
    for (int i = 0; i < 6; i++) {
        G.ActiveTexture(GL_TEXTURE4 + i);
        G.BindTexture(GL_TEXTURE_2D, rtT[TX[i]]);
    }
    G.ActiveTexture(GL_TEXTURE3);
    G.BindTexture(GL_TEXTURE_2D, rtHZ);
    G.ActiveTexture(GL_TEXTURE0);
    G.Disable(GL_BLEND);
    G.Disable(GL_DEPTH_TEST);
    G.UseProgram(rtPC);
    G.Uniform3f(G.GetUniformLocation(rtPC, "uHS"), (float)rtHW, (float)rtHH,
                rtPH && rtHon > 0 && rtNG_ > 0 ? 1.0f : 0.0f);
    G.Uniform2f(rtUc[0], (float)w, (float)h);
    G.Uniform2f(rtUc[1], (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)));
    G.Uniform1f(rtUc[2], (float)C3f);
    G.Uniform1f(rtUf[3], (float)OPX_TR);
    {
        float R12[12];
        rtReflU(R12);
        G.Uniform3f(rtUr[0], R12[0], R12[1], R12[2]);
        G.Uniform3f(rtUr[1], R12[3], R12[4], R12[5]);
        G.Uniform3f(rtUr[2], R12[6], R12[7], R12[8]);
        G.Uniform3f(rtUr[3], R12[9], R12[10], R12[11]);
        float LT[65];
        int nl = rtLightsU(LT);
        float L4[64];
        for (int i = 0; i < nl; i++) {
            memcpy(L4 + i * 8, LT + 1 + i * 8, 3 * 4);
            L4[i * 8 + 3] = LT[1 + i * 8 + 6];
            memcpy(L4 + i * 8 + 4, LT + 1 + i * 8 + 3, 3 * 4);
            L4[i * 8 + 7] = 0;
        }
        G.Uniform1i(rtUl[0], nl);
        if (nl) G.Uniform4fv(rtUl[1], nl * 2, L4);
    }
    /* 평면 거울 그림 */
    G.ActiveTexture(GL_TEXTURE0 + 10);
    G.BindTexture(GL_TEXTURE_2D, MIRON ? (GLuint)MRTEX : 0);
    G.ActiveTexture(GL_TEXTURE0 + 11);
    G.BindTexture(GL_TEXTURE_2D, rtT[RT_MN]);
    G.ActiveTexture(GL_TEXTURE0 + 12);
    G.BindTexture(GL_TEXTURE_2D, rtT[RT_MB]);
    G.ActiveTexture(GL_TEXTURE0 + 14);
    G.BindTexture(GL_TEXTURE_2D, rtT[RT_BN]);
    G.ActiveTexture(GL_TEXTURE0 + 15);
    G.BindTexture(GL_TEXTURE_2D, rtT[RT_FX]);
    G.ActiveTexture(GL_TEXTURE0);
    G.Uniform1f(G.GetUniformLocation(rtPC, "uMRo"), MIRON ? 1.0f : 0.0f);
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb);
    G.EnableVertexAttribArray(1);
    G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    {
        GLint uph = G.GetUniformLocation(rtPC, "uPh");
        if (rtNM_ > 0) { /* 1 단계: 맨 앞 금속의 반사 · 반짝임까지 끝난 색 → MC (유리 너머로 비칠 때 그대로 씀) */
            GX.BindFramebuffer(0x8D40, rtFbo);
            GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0);
            GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_MC], 0);
            G.ActiveTexture(GL_TEXTURE0 + 13);
            G.BindTexture(GL_TEXTURE_2D, 0);
            G.ActiveTexture(GL_TEXTURE0);
            if (GX.Scissor) {
                G.Enable(GL_SCISSOR_TEST);
                GX.Scissor(rtBB[0], rtBB[1], rtBB[2] - rtBB[0], rtBB[3] - rtBB[1]);
            }
            G.Uniform1f(uph, 1.0f);
            G.DrawArrays(GL_TRIANGLES, 0, 3);
            G.Uniform1f(uph, 0.0f);
            G.Disable(GL_SCISSOR_TEST);
            GX.BindFramebuffer(0x8D40, (GLuint)of);
        }
        G.ActiveTexture(GL_TEXTURE0 + 13);
        G.BindTexture(GL_TEXTURE_2D, rtT[RT_MC]);
        G.ActiveTexture(GL_TEXTURE0);
        G.Uniform1f(uph, 0.0f);
    }
    /* (최적화) 유리 · 금속 칸만 합성 */
    if (GX.Scissor) {
        G.Enable(GL_SCISSOR_TEST);
        GX.Scissor(rtBB[0], rtBB[1], rtBB[2] - rtBB[0], rtBB[3] - rtBB[1]);
    }
    G.DrawArrays(GL_TRIANGLES, 0, 3);
    G.Disable(GL_SCISSOR_TEST);
    G.DisableVertexAttribArray(1);
    for (int u = 13; u <= 15; u++) {
        G.ActiveTexture(GL_TEXTURE0 + u);
        G.BindTexture(GL_TEXTURE_2D, 0);
    }
    G.ActiveTexture(GL_TEXTURE0);
    G.Enable(GL_BLEND);
    G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    G.Enable(GL_DEPTH_TEST);
    G.DepthFunc(GL_LEQUAL);
    G.ActiveTexture(GL_TEXTURE3);
    G.BindTexture(GL_TEXTURE_2D, rtT[RT_FN]);
    G.ActiveTexture(GL_TEXTURE0);
}
