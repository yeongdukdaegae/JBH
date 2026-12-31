/* r03e_hdr.c — HDR · 블룸 · 둘레 가림 · 깊이
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* opx.setHDR — 3D 를 16 비트 실수 판에 그림 (배경 · 하늘은 시작할 때 화면에서 옮김) → 효과 (그림자 · 가림 · 블룸)
 *   까지 1 을 넘는 밝기로 → 끝에서 노출 · 톤매핑해 화면에
 *   판의 값 = 감마 색 그대로 (1 을 넘을 수 있음) 라 반투명 섞기 · 안개 · 곱하는 효과의 모양은 예전과 같음 · 노출 ·
 *     톤매핑만 선형으로 풀어 셈 · JDH_NOHDR=1 = 끔 */
static GLuint hdFbo, hdT, hdD, hdL, hdX[2], hdPT, hdPL, hdPX;
static int hdW, hdH, hdOK = -1, hdXi, hdXn;
static double hdXt;
static void(APIENTRY *hdBlit)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);

static void hdTex(GLuint t, GLint ifm, int w, int h, GLint fl) {
    int dp = ifm == 0x88F0;
    G.BindTexture(GL_TEXTURE_2D, t);
    G.TexImage2D(GL_TEXTURE_2D, 0, ifm, w, h, 0, dp ? 0x84F9 : GL_RGBA, dp ? 0x84FA : GL_FLOAT, NULL);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fl);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fl == GL_LINEAR_MIPMAP_NEAREST ? GL_LINEAR : fl);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static int hdInit(void) {
    if (hdOK >= 0) return hdOK;
    hdOK = 0;
    if (getenv("JDH_NOHDR") || !rtGLInit()) return 0;
    *(void **)&hdBlit = SDL_GL_GetProcAddress("glBlitFramebuffer");
    if (!hdBlit) return 0;
    static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
    static const char *FT =
        "#version 120\nuniform sampler2D uS, uX; uniform vec2 uDst; uniform float uE; uniform int uTm;\n"
        "void main() { vec3 c = pow(max(texture2D(uS, gl_FragCoord.xy / uDst).rgb, vec3(0.0)), vec3(2.2)); "
        "float e = uE > 0.0 ? uE : texture2D(uX, vec2(0.5)).r; c *= e;\n"
        "  if (uTm == 1) { float p = max(c.r, max(c.g, c.b)); if (p > 0.6) { "
        "float q = 1.0 - 0.16 / (p - 0.2); c = mix(c * (q / p), vec3(q), 1.0 - 1.0 / (0.15 * (p - q) "
        "+ 1.0)); } }\n" /* 부드럽게: 0.6 (선형) 까지 그대로 · 그 위만 1 로 다가가며 흰색으로 */
        "  else if (uTm == 2) { c = c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14); }\n" /* 영화: ACES 근사 */
        "  gl_FragColor = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0); }\n";
    static const char *FL =
        "#version 120\nuniform sampler2D uS; uniform vec2 uDst;\nvoid main() { "
        "vec2 uv = gl_FragCoord.xy / uDst; float s = 0.0; for (int y = 0; y < 2; y++) for (int x = 0; x < 2; "
        "x++) { vec3 c = pow(max(texture2D(uS, uv + (vec2(float(x), float(y)) - 0.5) * 0.5 / uDst).rgb, "
        "vec3(0.0)), vec3(2.2)); s += log(max(dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-3)); } "
        "gl_FragColor = vec4(s * 0.25); }\n";
    static const char *FX = "#version 120\nuniform sampler2D uS, uX; uniform float uE;\nvoid main() { "
                            "float e = clamp(0.2 / exp(texture2D(uS, vec2(0.5), 12.0).r), 0.25, 6.0); "
                            "gl_FragColor = vec4(mix(texture2D(uX, vec2(0.5)).r, e, uE)); }\n";
    hdPT = rtProg(VSQ, FT, 1);
    hdPL = rtProg(VSQ, FL, 1);
    hdPX = rtProg(VSQ, FX, 1);
    if (!hdPT || !hdPL || !hdPX) return 0;
    GX.GenFramebuffers(1, &hdFbo);
    GX.GenTextures(1, &hdT);
    GX.GenTextures(1, &hdD);
    GX.GenTextures(1, &hdL);
    GX.GenTextures(2, hdX);
    hdOK = 1;
    return 1;
}

static int hdBegin(int w, int h, GLuint *of) {
    if (!OPX_HDR || MIRP || w < 16 || h < 16 || !hdInit()) return 0;
    GLint o, ob;
    G.GetIntegerv(0x8CA6, &o);
    G.ActiveTexture(GL_TEXTURE0);
    G.GetIntegerv(GL_TEXTURE_BINDING_2D, &ob);
    GX.BindFramebuffer(0x8D40, hdFbo);
    if (hdW != w || hdH != h) {
        hdTex(hdT, 0x881A, w, h, GL_NEAREST);
        hdTex(hdD, 0x88F0 /* DEPTH24_STENCIL8 */, w, h, GL_NEAREST);
        hdTex(hdL, 0x881A, 64, 64, GL_LINEAR_MIPMAP_NEAREST);
        hdTex(hdX[0], 0x881A, 1, 1, GL_NEAREST);
        hdTex(hdX[1], 0x881A, 1, 1, GL_NEAREST);
        hdW = w;
        hdH = h;
        hdXn = 0;
    }
    GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, hdT, 0);
    GX.FramebufferTexture2D(0x8D40, 0x821A, GL_TEXTURE_2D, hdD, 0);
    G.BindTexture(GL_TEXTURE_2D, (GLuint)ob);
    if (GX.CheckFramebufferStatus(0x8D40) != 0x8CD5) {
        GX.BindFramebuffer(0x8D40, (GLuint)o);
        hdOK = 0;
        rt_sys("optix: 16 비트 판을 만들지 못해 보통 밝기로 그립니다");
        return 0;
    }
    GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST);
    G.Disable(GL_SCISSOR_TEST);
    GX.BindFramebuffer(0x8CA8 /* READ */, (GLuint)o);
    hdBlit(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    GX.BindFramebuffer(0x8D40, hdFbo);
    if (sc) G.Enable(GL_SCISSOR_TEST);
    *of = (GLuint)o;
    return 1;
}

static void hdQuad(GLuint p, GLuint s, GLuint x, int w, int h, float e) {
    G.UseProgram(p);
    G.Viewport(0, 0, w, h);
    G.ActiveTexture(GL_TEXTURE1);
    G.BindTexture(GL_TEXTURE_2D, x);
    G.ActiveTexture(GL_TEXTURE0);
    G.BindTexture(GL_TEXTURE_2D, s);
    G.Uniform1i(G.GetUniformLocation(p, "uS"), 0);
    G.Uniform1i(G.GetUniformLocation(p, "uX"), 1);
    G.Uniform2f(G.GetUniformLocation(p, "uDst"), (float)w, (float)h);
    G.Uniform1f(G.GetUniformLocation(p, "uE"), e);
    G.Uniform1i(G.GetUniformLocation(p, "uTm"), OPX_TONE);
    G.DrawArrays(GL_TRIANGLES, 0, 3);
}

static void hdEnd(int w, int h, GLuint of) {
    G.Disable(GL_DEPTH_TEST);
    G.Disable(GL_BLEND);
    GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST);
    G.Disable(GL_SCISSOR_TEST);
    G.DepthMask(GL_FALSE);
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb);
    G.EnableVertexAttribArray(1);
    G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    if (OPX_EXPO <= 0) { /* 자동 노출: 화면 밝기의 로그 평균 → 0.2 에 맞추는 배수 · 눈처럼 천천히 (처음은 바로) */
        double t = perf_now(), dt = fmax(0, fmin(0.5, (t - hdXt) / 1000));
        hdXt = t;
        GX.FramebufferTexture2D(0x8D40, 0x821A, GL_TEXTURE_2D, 0, 0);
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, hdL, 0);
        hdQuad(hdPL, hdT, 0, 64, 64, 0);
        G.BindTexture(GL_TEXTURE_2D, hdL);
        G.GenerateMipmap(GL_TEXTURE_2D);
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, hdX[!hdXi], 0);
        hdQuad(hdPX, hdL, hdX[hdXi], 1, 1, hdXn ? (float)(1 - exp(-1.6 * dt)) : 1);
        hdXi = !hdXi;
        hdXn = 1;
    } else hdXn = 0;
    GX.BindFramebuffer(0x8D40, of);
    hdQuad(hdPT, hdT, hdX[hdXi], w, h, (float)OPX_EXPO);
    G.ActiveTexture(GL_TEXTURE1);
    G.BindTexture(GL_TEXTURE_2D, 0);
    G.ActiveTexture(GL_TEXTURE0);
    G.DisableVertexAttribArray(1);
    G.Enable(GL_BLEND);
    G.Enable(GL_DEPTH_TEST);
    if (sc) G.Enable(GL_SCISSOR_TEST);
}

/* opx.setBloom — 3D 그림을 베껴 밝은 곳만 (부드러운 문턱) 반 크기로 → 1/2 씩 줄이며 번짐 (dual filter) → 키우며 더함
 * → 화면에 더해 섞음 · 2D / UI 는 그 뒤라 번지지 않음 */
static GLuint blFbo, blT[8], blP0, blPD, blPU, blPC;
static int blW, blH, blL, blOK = -1;

static int blInit(void) {
    if (blOK >= 0) return blOK;
    blOK = 0;
    if (!rtGLInit()) return 0;
    static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
    static const char *F0 =
        "#version 120\nuniform sampler2D uS; uniform vec2 uSrc, uDst; uniform vec2 uTh;\n"
        "vec3 pf(vec3 c) { float br = max(c.r, max(c.g, c.b)); "
        "if (!(c.r + c.g + c.b < 1e4)) return vec3(0.0); "
        "float sf = clamp(br - uTh.x + uTh.y, 0.0, 2.0 * uTh.y); sf = sf * sf / (4.0 * uTh.y + 1e-4); "
        "return c * (max(sf, br - uTh.x) / max(br, 1e-4)); }\n"
        "void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 0.5 / uSrc; "
        "gl_FragColor = vec4(0.25 * (pf(texture2D(uS, uv + vec2(-h.x, -h.y)).rgb) + pf(texture2D(uS, "
        "uv + vec2(h.x, -h.y)).rgb) + pf(texture2D(uS, uv + vec2(-h.x, h.y)).rgb) + pf(texture2D(uS, "
        "uv + h).rgb)), 1.0); }\n";
    static const char *FD =
        "#version 120\nuniform sampler2D uS; uniform vec2 uSrc, uDst;\n"
        "void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 1.0 / uSrc; "
        "vec3 c = texture2D(uS, uv).rgb * 4.0 + texture2D(uS, uv - h).rgb + texture2D(uS, "
        "uv + h).rgb + texture2D(uS, uv + vec2(h.x, -h.y)).rgb + texture2D(uS, uv - vec2(h.x, -h.y)).rgb; "
        "gl_FragColor = vec4(c / 8.0, 1.0); }\n";
    static const char *FU =
        "#version 120\nuniform sampler2D uS; uniform vec2 uSrc, uDst;\n"
        "void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 0.5 / uSrc; "
        "vec3 c = texture2D(uS, uv + vec2(-2.0 * h.x, 0.0)).rgb + texture2D(uS, uv + vec2(2.0 * h.x, "
        "0.0)).rgb + texture2D(uS, uv + vec2(0.0, 2.0 * h.y)).rgb + texture2D(uS, uv + vec2(0.0, "
        "-2.0 * h.y)).rgb\n"
        " + 2.0 * (texture2D(uS, uv + h).rgb + texture2D(uS, uv - h).rgb + texture2D(uS, uv + vec2(h.x, "
        "-h.y)).rgb + texture2D(uS, uv + vec2(-h.x, h.y)).rgb); gl_FragColor = vec4(c / 12.0, 1.0); }\n";
    static const char *FC =
        "#version 120\nuniform sampler2D uS; uniform vec2 uDst; uniform float uK;\n"
        "void main() { gl_FragColor = vec4(texture2D(uS, gl_FragCoord.xy / uDst).rgb * uK, 1.0); }\n";
    blP0 = rtProg(VSQ, F0, 1);
    blPD = rtProg(VSQ, FD, 1);
    blPU = rtProg(VSQ, FU, 1);
    blPC = rtProg(VSQ, FC, 1);
    if (!blP0 || !blPD || !blPU || !blPC) return 0;
    GX.GenFramebuffers(1, &blFbo);
    GX.GenTextures(8, blT);
    blOK = 1;
    return 1;
}

static float blK(void) {
    const char *e = getenv("JDH_BLK");
    return e ? (float)atof(e) : 4.0f;
}

static float blTh(void) {
    const char *e = getenv("JDH_BLTH");
    return e ? (float)atof(e) : 0.7f;
}

static void blPass(GLuint prog, GLuint src, int sw, int sh, GLuint dst, int dw, int dh, float k) {
    if (dst) {
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, dst, 0);
    }
    G.Viewport(0, 0, dw, dh);
    G.UseProgram(prog);
    G.BindTexture(GL_TEXTURE_2D, src);
    G.Uniform1i(G.GetUniformLocation(prog, "uS"), 0);
    G.Uniform2f(G.GetUniformLocation(prog, "uSrc"), (float)sw, (float)sh);
    G.Uniform2f(G.GetUniformLocation(prog, "uDst"), (float)dw, (float)dh);
    G.Uniform2f(G.GetUniformLocation(prog, "uTh"), hdOn ? 1.0f : blTh(), 0.25f);
    G.Uniform1f(G.GetUniformLocation(prog, "uK"), k);
    G.DrawArrays(GL_TRIANGLES, 0, 3);
}

static float BL_MUL = 1; /* 2D 는 밝은 면이 넓어 절반 (o2Bloom) */

static void blGL(int w, int h) {
    if (!OPX_BLOOM || MIRP || w < 16 || h < 16 || !blInit()) return;
    {
        static int off = -1;
        if (off < 0) off = getenv("JDH_NOBLOOM") != NULL;
        if (off) return;
    }
    static int fmH = 0;
    if (blW != w || blH != h || fmH != hdOn) {
        fmH = hdOn; /* 판: 0 = 화면 그대로 · i = 1/2^i */
        int L = 0;
        while (L < 6 && (w >> (L + 1)) >= 8 && (h >> (L + 1)) >= 8) L++;
        blL = L;
        blW = w;
        blH = h;
        G.ActiveTexture(GL_TEXTURE0);
        for (int i = hdOn ? 1 : 0; i <= L; i++) {
            G.BindTexture(GL_TEXTURE_2D, blT[i]);
            G.TexImage2D(GL_TEXTURE_2D, 0, hdOn ? 0x881A /* RGBA16F */ : GL_RGBA8, i ? w >> i : w, i ? h >> i : h, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, NULL);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
    }
    if (blL < 2) return;
    GLint of;
    G.GetIntegerv(0x8CA6, &of);
    GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST);
    G.Disable(GL_DEPTH_TEST);
    G.Disable(GL_BLEND);
    G.Disable(GL_SCISSOR_TEST);
    G.DepthMask(GL_FALSE);
    G.ActiveTexture(GL_TEXTURE0);
    /* 16 비트 판은 그림이 이미 텍스쳐 — 베끼지 않고 바로 읽음 */
    if (!hdOn) {
        G.BindTexture(GL_TEXTURE_2D, blT[0]);
        GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    }
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb);
    G.EnableVertexAttribArray(1);
    G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    GX.BindFramebuffer(0x8D40, blFbo);
    blPass(blP0, hdOn ? hdT : blT[0], w, h, blT[1], w >> 1, h >> 1, 1);
    for (int i = 1; i < blL; i++) blPass(blPD, blT[i], w >> i, h >> i, blT[i + 1], w >> (i + 1), h >> (i + 1), 1);
    G.Enable(GL_BLEND);
    G.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    for (int i = blL - 1; i >= 1; i--) blPass(blPU, blT[i + 1], w >> (i + 1), h >> (i + 1), blT[i], w >> i, h >> i, 1);
    GX.BindFramebuffer(0x8D40, (GLuint)of);
    /* 단계마다 더해졌으니 단계 수로 나눔 */
    blPass(blPC, blT[1], w >> 1, h >> 1, 0, w, h, blK() * BL_MUL * (hdOn ? 0.3f : 1) / (float)blL);
    G.DisableVertexAttribArray(1);
    G.BindTexture(GL_TEXTURE_2D, 0);
    G.Viewport(0, 0, w, h);
    G.Enable(GL_DEPTH_TEST);
    if (sc) G.Enable(GL_SCISSOR_TEST);
    G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

/* opx.setAO — 화면 공간 둘레 가림: 깊이를 베껴 화소마다 둘레 12 곳 (반지름 0.6 m · 돌린 나선) 을 보고 가려진 만큼
 * 어둡게 → 반 크기 판 → 화면에 곱해 섞음 (하늘 · 먼 곳은 그대로) */
static GLuint aoFbo, aoT[3], aoP, aoPC;
static int aoW, aoH, aoOK = -1;

static int aoInit(void) {
    if (aoOK >= 0) return aoOK;
    aoOK = 0;
    if (!rtGLInit()) return 0;
    static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
    static const char *FA =
        "#version 120\nuniform sampler2D uD; uniform vec2 uVp, uAB, uDst; uniform float uF, uR, uK;\n"
        "float lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n"
        /* 화소 한가운데 (깊이와 자리가 어긋나면 비스듬한 면에 줄무늬) */
        "vec3 vp(vec2 p) { p = floor(p) + 0.5; float z = lz(texture2D(uD, p / uVp).r); return vec3((p - uVp * 0.5) / uF * z, z); }\n"
        "void main() { vec2 px = floor(gl_FragCoord.xy / uDst * uVp) + 0.5; "
        "float d0 = texture2D(uD, px / uVp).r; if (d0 >= 0.99999) { gl_FragColor = vec4(1.0); return; }\n"
        " vec3 P = vp(px), a1 = vp(px + vec2(1.0, 0.0)) - P, a2 = P - vp(px - vec2(1.0, 0.0)), "
        "b1 = vp(px + vec2(0.0, 1.0)) - P, b2 = P - vp(px - vec2(0.0, 1.0));\n"
        " vec3 Px = abs(a1.z) < abs(a2.z) ? a1 : a2, Py = abs(b1.z) < abs(b2.z) ? b1 : b2; "
        /* 깊이 차가 작은 쪽 이웃으로 법선 (가장자리 · 계단 줄무늬 없게) */
        "vec3 n = normalize(cross(Px, Py)); if (dot(n, P) > 0.0) n = -n;\n"
        " if (uK < 0.0) { gl_FragColor = vec4(fract(P.z / 4.0), fract(P.z), n.y * 0.5 + 0.5, 1.0); return; }\n"
        " float rp = uR * uF / P.z; float ez = clamp(log2(P.z + 1.0) / 14.0, 0.0, 0.999) * 255.0; "
        "vec3 E = vec3(floor(ez) / 255.0, fract(ez), 1.0); if (rp < 1.5) { gl_FragColor = vec4(1.0, E); "
        "return; } rp = min(rp, 120.0);\n"
        " vec2 g4 = mod(floor(gl_FragCoord.xy), 4.0); "
        "float an = 6.2831853 * fract((g4.x * 4.0 + g4.y) * 0.4375 + 0.03), rj = fract((g4.x * 4.0 + g4.y) "
        "* 0.8125 + 0.03), ao = 0.0;\n"
        " for (int i = 0; i < 12; i++) { float t = (float(i) + rj) / 12.0, a = an + float(i) * 2.3999632; "
        "vec2 o = vec2(cos(a), sin(a)) * rp * t; vec3 Q = vp(px + o), v = Q - P; float vv = dot(v, v);\n"
        "  ao += max(0.0, dot(v, n) - 0.004 * P.z) / (vv + 0.01) * (1.0 - smoothstep(uR * uR, 4.0 * uR * uR, vv)); }\n"
        " ao = clamp(1.0 - uK * uR * ao / 12.0, 0.0, 1.0); ao = 0.22 + 0.78 * ao * ao; "
        "ao = mix(ao, 1.0, smoothstep(60.0, 120.0, P.z)); gl_FragColor = vec4(ao, E); }\n";
    /* 4 × 4 칸 평균 (무늬 한 벌이 꼭 한 번씩 → 점무늬 없음) · 깊이가 다른 칸은 빼서 물체 가장자리로 번지지 않게 */
    static const char *FC =
        "#version 120\nuniform sampler2D uS, uD; uniform vec2 uSrc, uDst, uAB;\n"
        "void main() { float d = texture2D(uD, gl_FragCoord.xy / uDst).r; if (d >= 0.99999) { "
        "gl_FragColor = vec4(1.0); return; } "
        "float z = uAB.y / ((2.0 * d - 1.0) - uAB.x), e0 = log2(z + 1.0) / 14.0 * 255.0, sw = 1e-4, "
        "sa = 1e-4;\n"
        "  vec2 b = floor(gl_FragCoord.xy / uDst * uSrc - 1.5); for (int j = 0; j < 4; j++) for (int i = 0; "
        "i < 4; i++) { vec3 t = texture2D(uS, (b + vec2(float(i), float(j)) + 0.5) / uSrc).rgb; "
        "float w = max(0.0, 1.0 - abs(t.g * 255.0 + t.b - e0) * 2.5); sw += w; sa += w * t.r; } "
        "gl_FragColor = vec4(vec3(sa / sw), 1.0); }\n";
    aoP = rtProg(VSQ, FA, 1);
    aoPC = rtProg(VSQ, FC, 1);
    if (!aoP || !aoPC) return 0;
    GX.GenFramebuffers(1, &aoFbo);
    GX.GenTextures(3, aoT);
    aoOK = 1;
    return 1;
}

/* 화면 깊이를 베낀 텍스쳐 — 구름 그림자 · 둘레 가림이 한 프레임에 한 번만 베껴 같이 씀 (둘 다 깊이를 바꾸지 않음) */
static GLuint dpT;
static int dpW, dpH, dpOK;

static GLuint dpCopy(int w, int h) {
    G.ActiveTexture(GL_TEXTURE0);
    if (!dpT) GX.GenTextures(1, &dpT);
    G.BindTexture(GL_TEXTURE_2D, dpT);
    if (dpW != w || dpH != h) {
        dpW = w;
        dpH = h;
        dpOK = 0;
        G.TexImage2D(GL_TEXTURE_2D, 0, 0x81A6, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        G.TexParameteri(GL_TEXTURE_2D, 0x884C, GL_NONE);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    if (!dpOK) {
        GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
        dpOK = 1;
    }
    return dpT;
}

static void aoGL(int w, int h, double n, double f) {
    if (!OPX_AO || MIRP || w < 16 || h < 16 || !aoInit()) return;
    {
        static int off = -1;
        if (off < 0) off = getenv("JDH_NOAO") != NULL;
        if (off) return;
    }
    int hw = (w + 1) / 2, hh = (h + 1) / 2;
    if (aoW != w || aoH != h) {
        aoW = w;
        aoH = h;
        G.ActiveTexture(GL_TEXTURE0);
        G.BindTexture(GL_TEXTURE_2D, aoT[1]);
        G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, hw, hh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    GLint of;
    G.GetIntegerv(0x8CA6, &of);
    GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST);
    GLuint dT = dpCopy(w, h);
    G.Disable(GL_DEPTH_TEST);
    G.Disable(GL_BLEND);
    G.Disable(GL_SCISSOR_TEST);
    G.DepthMask(GL_FALSE);
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb);
    G.EnableVertexAttribArray(1);
    G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    GX.BindFramebuffer(0x8D40, aoFbo);
    GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, aoT[1], 0);
    G.Viewport(0, 0, hw, hh);
    G.UseProgram(aoP);
    G.Uniform1i(G.GetUniformLocation(aoP, "uD"), 0);
    G.Uniform2f(G.GetUniformLocation(aoP, "uVp"), (float)w, (float)h);
    G.Uniform2f(G.GetUniformLocation(aoP, "uDst"), (float)hw, (float)hh);
    G.Uniform2f(G.GetUniformLocation(aoP, "uAB"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)));
    G.Uniform1f(G.GetUniformLocation(aoP, "uF"), (float)C3f);
    {
        const char *e = getenv("JDH_AOR"), *k = getenv("JDH_AOK");
        G.Uniform1f(G.GetUniformLocation(aoP, "uR"), e ? (float)atof(e) : 0.6f);
        G.Uniform1f(G.GetUniformLocation(aoP, "uK"), k ? (float)atof(k) : 1.3f);
    }
    G.DrawArrays(GL_TRIANGLES, 0, 3);
    GX.BindFramebuffer(0x8D40, (GLuint)of);
    G.Viewport(0, 0, w, h);
    /* 곱하기 (JDH_AODBG = 가림만 보기) */
    G.Enable(GL_BLEND);
    if (getenv("JDH_AODBG")) G.BlendFuncSeparate(GL_ONE, GL_ZERO, GL_ZERO, GL_ONE);
    else G.BlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
    G.UseProgram(aoPC);
    G.ActiveTexture(GL_TEXTURE1);
    G.BindTexture(GL_TEXTURE_2D, dT);
    G.ActiveTexture(GL_TEXTURE0);
    G.BindTexture(GL_TEXTURE_2D, aoT[1]);
    G.Uniform1i(G.GetUniformLocation(aoPC, "uD"), 1);
    G.Uniform2f(G.GetUniformLocation(aoPC, "uAB"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)));
    G.Uniform1i(G.GetUniformLocation(aoPC, "uS"), 0);
    G.Uniform2f(G.GetUniformLocation(aoPC, "uSrc"), (float)hw, (float)hh);
    G.Uniform2f(G.GetUniformLocation(aoPC, "uDst"), (float)w, (float)h);
    G.DrawArrays(GL_TRIANGLES, 0, 3);
    G.DisableVertexAttribArray(1);
    G.BindTexture(GL_TEXTURE_2D, 0);
    G.Enable(GL_DEPTH_TEST);
    if (sc) G.Enable(GL_SCISSOR_TEST);
    G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

/* 구름 그림자 (tra.setCloud) — 화면 깊이로 각 점의 자리를 되살려 해 쪽으로 구름 평면까지 올라가 구름 그림의 덮임을
 *   읽고 곱해서 어둡게
 *   하늘에 그리는 구름과 같은 크기 · 흐름 · 해가 낮으면 옅어짐 · 멀면 (구름이 안 보이는 거리) 사라짐 ·
 *     JDH_NOCLOUDSH=1 끔 · JDH_CLSK = 진하기 (기본 0.45) */
static GLuint clP, clGT;
static int clOK = -1;
static Img *clGI;

static void clGL(int w, int h, double n, double f) {
    float u[17];
    if (w < 16 || h < 16 || !clParams(n, f, u)) return;
    Img *im = clImg;
    if (clOK < 0) {
        clOK = 0;
        if (!rtGLInit()) return;
        static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
        static const char *FS =
            "#version 120\nuniform sampler2D uD, uC; uniform vec2 uVp, uAB, uOf; uniform float uF, uH, uT, uK, uR, uDb;\n"
            "uniform vec3 uE, uR3, uU, uFw, uL;\n"
            "void main() { vec2 px = floor(gl_FragCoord.xy) + 0.5; float d0 = texture2D(uD, px / uVp).r; "
            "if (d0 >= 0.99999) { gl_FragColor = vec4(1.0); return; }\n"
            " float z = uAB.y / ((2.0 * d0 - 1.0) - uAB.x); vec2 q = (px - uVp * 0.5) / uF * z; "
            "vec3 W = uE + uR3 * q.x + uU * q.y + uFw * z;\n"
            " float up = uH - W.y; if (up <= 0.0) { gl_FragColor = vec4(1.0); return; }\n"
            " vec3 Q = W + uL * (up / uL.y); vec2 uv = Q.xz / uT + uOf; float a = texture2D(uC, uv).a;\n"
            " float dd = length(W.xz - uE.xz); a *= 1.0 - smoothstep(uR * 0.45, uR, dd);\n"
            " if (uDb > 0.5) { gl_FragColor = vec4(fract(uv), a, 1.0); return; } gl_FragColor = vec4(vec3(1.0 - uK * a), 1.0); }\n";
        clP = rtProg(VSQ, FS, 1);
        if (!clP) return;
        GX.GenTextures(1, &clGT);
        clOK = 1;
    }
    if (!clOK) return;
    G.ActiveTexture(GL_TEXTURE1);
    G.BindTexture(GL_TEXTURE_2D, clGT);
    if (clGI != im) {
        clGI = im;
        G.PixelStorei(0x0CF2, 0);
        G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, im->w, im->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, im->px);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (G.GenerateMipmap) {
            G.GenerateMipmap(GL_TEXTURE_2D);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        } else G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    G.ActiveTexture(GL_TEXTURE0);
    GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST);
    dpCopy(w, h);
    G.Disable(GL_DEPTH_TEST);
    G.Disable(GL_SCISSOR_TEST);
    G.DepthMask(GL_FALSE);
    /* JDH_CLDBG = 그림 자리 · 덮임만 */
    int dbg = getenv("JDH_CLDBG") != NULL;
    G.Enable(GL_BLEND);
    if (dbg) G.BlendFuncSeparate(GL_ONE, GL_ZERO, GL_ZERO, GL_ONE);
    else G.BlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb);
    G.EnableVertexAttribArray(1);
    G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    GLuint p = clP;
    G.UseProgram(p);
    G.Uniform1i(G.GetUniformLocation(p, "uD"), 0);
    G.Uniform1i(G.GetUniformLocation(p, "uC"), 1);
    G.Uniform2f(G.GetUniformLocation(p, "uVp"), (float)w, (float)h);
    G.Uniform2f(G.GetUniformLocation(p, "uAB"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)));
    G.Uniform2f(G.GetUniformLocation(p, "uOf"), u[11], u[12]);
    G.Uniform1f(G.GetUniformLocation(p, "uF"), u[3]);
    G.Uniform1f(G.GetUniformLocation(p, "uH"), u[4]);
    G.Uniform1f(G.GetUniformLocation(p, "uT"), u[5]);
    G.Uniform1f(G.GetUniformLocation(p, "uK"), u[6]);
    G.Uniform1f(G.GetUniformLocation(p, "uR"), u[7]);
    G.Uniform3f(G.GetUniformLocation(p, "uE"), WOF(C3E[0], 0), (float)C3E[1], WOF(C3E[2], 2));
    G.Uniform3f(G.GetUniformLocation(p, "uR3"), (float)C3R[0], (float)C3R[1], (float)C3R[2]);
    G.Uniform3f(G.GetUniformLocation(p, "uU"), (float)C3U[0], (float)C3U[1], (float)C3U[2]);
    G.Uniform3f(G.GetUniformLocation(p, "uFw"), (float)C3F[0], (float)C3F[1], (float)C3F[2]);
    G.Uniform3f(G.GetUniformLocation(p, "uL"), u[8], u[9], u[10]);
    G.Uniform1f(G.GetUniformLocation(p, "uDb"), dbg ? 1.0f : 0.0f);
    G.ActiveTexture(GL_TEXTURE1);
    G.BindTexture(GL_TEXTURE_2D, clGT);
    G.ActiveTexture(GL_TEXTURE0);
    G.DrawArrays(GL_TRIANGLES, 0, 3);
    G.DisableVertexAttribArray(1);
    G.ActiveTexture(GL_TEXTURE1);
    G.BindTexture(GL_TEXTURE_2D, 0);
    G.ActiveTexture(GL_TEXTURE0);
    G.BindTexture(GL_TEXTURE_2D, 0);
    G.Enable(GL_DEPTH_TEST);
    if (sc) G.Enable(GL_SCISSOR_TEST);
    G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

/* 환경 반사 그림을 셰이더에 (칸 12 · 13) · 새로 만든 것은 이때 올림 */
static void envBind(GLuint p, int i) {
    EnvM *E = i >= 0 ? &ENVS[i] : NULL;
    if (!E || !E->ready) {
        G.Uniform1i(G.GetUniformLocation(p, "uEnv"), 0);
        return;
    }
    if (E->up) {
        E->up = 0;
        if (!E->tA) {
            GLuint t[2];
            GX.GenTextures(2, t);
            E->tA = t[0];
            E->tB = t[1];
        }
        G.ActiveTexture(GL_TEXTURE0 + 12);
        G.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        for (int k = 0; k < 2; k++) {
            G.BindTexture(GL_TEXTURE_2D, k ? E->tB : E->tA);
            G.TexImage2D(GL_TEXTURE_2D, 0, 0x881A /* RGBA16F */, k ? 128 : E->aw, k ? 384 : E->ah, 0, GL_RGBA, GL_FLOAT,
                         k ? E->B : E->A);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, k ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
            if (!k) G.GenerateMipmap(GL_TEXTURE_2D);
        }
    }
    G.ActiveTexture(GL_TEXTURE0 + 12);
    G.BindTexture(GL_TEXTURE_2D, E->tA);
    G.ActiveTexture(GL_TEXTURE0 + 13);
    G.BindTexture(GL_TEXTURE_2D, E->tB);
    G.ActiveTexture(GL_TEXTURE0);
    G.Uniform1i(G.GetUniformLocation(p, "uEnv"), i ? 2 : 1);
    if (i) {
        G.Uniform3f(G.GetUniformLocation(p, "uEnC"), WOF(E->c[0], 0), (float)E->c[1], WOF(E->c[2], 2));
        G.Uniform3f(G.GetUniformLocation(p, "uEnL"), WOF(E->lo[0], 0), (float)E->lo[1], WOF(E->lo[2], 2));
        G.Uniform3f(G.GetUniformLocation(p, "uEnH"), WOF(E->hi[0], 0), (float)E->hi[1], WOF(E->hi[2], 2));
    }
}
