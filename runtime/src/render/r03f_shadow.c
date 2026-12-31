/* r03f_shadow.c — 그림자 지도 · 한 프레임 그리기 (glDraw3)
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 해 그림자 지도 그리기 (값은 위 shCams · 비교는 셰이더의 shV · shK) · JDH_NOSHADOW=1 끔 */
static GLuint shFbo, shT[2];
static int shOK = -1, shTW, shTH;

static int shInit(void) {
    if (shOK >= 0) return shOK;
    shOK = 0;
    if (!rtGLInit()) return 0;
    GX.GenFramebuffers(1, &shFbo);
    GX.GenTextures(2, shT);
    return shOK = 1;
}

/* 그림자 값 (SHU) 을 셰이더에 (지도 = 텍스쳐 칸 14) · 지도를 그리는 동안 · 없으면 0 */
static void shUni(GLuint p) {
    G.Uniform1i(G.GetUniformLocation(p, "uShM"), 14);
    G.Uniform1i(G.GetUniformLocation(p, "uShOn"), shOn);
    G.Uniform1i(G.GetUniformLocation(p, "uLsN"), lsOn ? LSn : 0);
    if (!shOn && !lsOn) return;
    const float *u = SHU;
    G.Uniform4f(G.GetUniformLocation(p, "uShA"), 1 / u[27], 1 / u[28], u[29], 0);
#define U3(nm, o) G.Uniform3fv(G.GetUniformLocation(p, nm), 1, u + (o))
    if (shOn) {
        U3("uShE", 8);
        U3("uShR", 11);
        U3("uShU", 14);
        U3("uShF", 17);
        U3("uShC", 20);
        U3("uShL", 23);
        U3("uSnP", 32);
        U3("uSnE", 35);
        U3("uSnC", 38);
        U3("uSfP", 41);
        U3("uSfE", 44);
        U3("uSfC", 47);
        G.Uniform4f(G.GetUniformLocation(p, "uShP"), u[1], u[3], u[2], u[26]);
        G.Uniform4f(G.GetUniformLocation(p, "uShQ"), u[6], u[7], u[4], u[5]);
    }
    if (lsOn) {
        G.Uniform4fv(G.GetUniformLocation(p, "uLsP"), LSn, u + 50);
        G.Uniform4fv(G.GetUniformLocation(p, "uLsZ"), LSn, u + 66);
        G.Uniform3fv(G.GetUniformLocation(p, "uLsR"), LSn, u + 82);
        G.Uniform3fv(G.GetUniformLocation(p, "uLsU"), LSn, u + 94);
    }
#undef U3
    G.ActiveTexture(GL_TEXTURE0 + 14);
    G.BindTexture(GL_TEXTURE_2D, shT[0]);
    G.ActiveTexture(GL_TEXTURE0);
}

static void shTexDepth(GLuint t, int w, int h) {
    G.BindTexture(GL_TEXTURE_2D, t);
    G.TexImage2D(GL_TEXTURE_2D, 0, 0x81A6, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    G.TexParameteri(GL_TEXTURE_2D, 0x884C, GL_NONE);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

/* 흘려 그리는 삼각형 (붙박이로 못 올린 물체 · 부드러운 몸 · 액체 등) 을 그림자 지도에 — 불투명만 (유리 · 섞기 ·
 *   잘라내는 잎 · 반투명 빼고) · JDH_NOSHSTREAM=1 끔
   화면 자리 (x, y, cz) 를 본 카메라로 세계 자리로 되돌려 빛 카메라로 그림 */
static void shDropOnly(void) { /* 본 그림에 남길 것만 */
    int k = 0;
    for (int i = 0; i < nRIT; i++)
        if (!RIT[i].sho) {
            if (k != i) RIT[k] = RIT[i];
            k++;
        }
    nRIT = k;
}

static GLuint shSP, shSB;
static GLint shSpE, shSpR, shSpU, shSpF, shSpP;
static float *shSV;
static int shSVc, shSN;

static void shStreamGet(double W,
                        double H) { /* 이번 프레임의 흘려 그리는 불투명 삼각형 → 세계 자리 (본 카메라로 되돌림) */
    shSN = 0;
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOSHSTREAM") != NULL;
    if (off || nT3B <= 0) return;
    int n = 0;
    for (int i = 0; i < nT3B; i++) {
        const Tri3 *T = &T3B[T3O[i]];
        if (T->rt || T->fr == 2 || T->bl || T->df || T->v[0].color.a < 250 || T->v[1].color.a < 250 ||
            T->v[2].color.a < 250)
            continue;
        if (shSVc < (n + 1) * 9) {
            shSVc = (n + 1) * 9 + 9 * 4096;
            shSV = jb_realloc(shSV, sizeof(float) * shSVc);
        }
        float *o = shSV + n * 9;
        n++;
        for (int k = 0; k < 3; k++) {
            double cz = T->cz[k], cx = (T->v[k].position.x - W / 2) * cz / C3f,
                   cy = (H / 2 - T->v[k].position.y) * cz / C3f;
            for (int q = 0; q < 3; q++) o[k * 3 + q] = (float)(C3E[q] + cx * C3R[q] + cy * C3U[q] + cz * C3F[q]);
        }
    }
    shSN = n;
}

static int shStreamNear(const double *p, double r) {
    for (int i = 0; i < shSN; i++) {
        const float *o = shSV + i * 9;
        double d[3] = {o[0] - p[0], o[1] - p[1], o[2] - p[2]};
        if (dot3(d, d) < r * r) return 1;
    }
    return 0;
}

static void shStream(const ShVw *C, int up) {
    int n = shSN;
    if (!n) return;
    if (!shSP) {
        static int bad;
        if (bad) return;
        static const char *VS =
            "#version 120\nattribute vec3 aP; uniform vec3 uE, uR, uU, uF; uniform vec4 uPj; void main() { "
            "vec3 d = aP - uE; float z = dot(d, uF); "
            "gl_Position = vec4(dot(d, uR) * uPj.x, dot(d, uU) * uPj.y, z * uPj.z + uPj.w, z); }\n";
        static const char *FS = "#version 120\nvoid main() { gl_FragColor = vec4(1.0); }\n";
        shSP = rtProg(VS, FS, 0);
        if (!shSP) {
            bad = 1;
            return;
        }
        shSpE = G.GetUniformLocation(shSP, "uE");
        shSpR = G.GetUniformLocation(shSP, "uR");
        shSpU = G.GetUniformLocation(shSP, "uU");
        shSpF = G.GetUniformLocation(shSP, "uF");
        shSpP = G.GetUniformLocation(shSP, "uPj");
        G.GenBuffers(1, &shSB);
    }
    GLint prog, ab;
    G.GetIntegerv(GL_CURRENT_PROGRAM, &prog);
    G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &ab);
    GLboolean cf = G.IsEnabled(GL_CULL_FACE);
    G.UseProgram(shSP);
#define U3(u, a) G.Uniform3f(u, (float)(a)[0], (float)(a)[1], (float)(a)[2])
    U3(shSpE, C->E);
    U3(shSpR, C->R);
    U3(shSpU, C->U);
    U3(shSpF, C->F);
#undef U3
    G.Uniform4f(shSpP, 2 * C->fl / C->S, 2 * C->fl / C->S, (C->f + C->n) / (C->f - C->n),
                -2 * C->f * C->n / (C->f - C->n));
    if (cf) G.Disable(GL_CULL_FACE);
    G.Enable(GL_DEPTH_TEST);
    G.DepthFunc(GL_LEQUAL);
    G.DepthMask(GL_TRUE);
    G.BindBuffer(GL_ARRAY_BUFFER, shSB);
    if (up) G.BufferData(GL_ARRAY_BUFFER, sizeof(float) * 9 * n, shSV, GL_STREAM_DRAW);
    G.EnableVertexAttribArray(1);
    G.VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 12, (void *)0);
    G.DrawArrays(GL_TRIANGLES, 0, n * 3);
    G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)ab);
    G.UseProgram((GLuint)prog);
    if (cf) G.Enable(GL_CULL_FACE);
}

/* 목록에서 꽉 찬 것만 (앞쪽에) · 나머지 (잎 · 풀 · 디더) 는 뒤쪽에 — 깊이 판 두 개로 나눠 그림 */
static RItem *shSI;
static int shSIc;

static int ritSolid(const RItem *r) {
    return r->col[3] >= 0.999f && r->df == 0 && (r->md == 0 || (r->md == 1 && !r->cut));
}

static void depDraw(int n, int cutToo, int S, int H, double a, double b) { /* shSI[0 … n) 을 깊이만 */
    RItem *full = RIT;
    int all = nRIT;
    static RItem *T;
    static int tc;
    if (tc < n) {
        tc = n + 256;
        T = jb_realloc(T, sizeof(RItem) * tc);
    }
    int k = 0, m = 0;
    for (int i = 0; i < n; i++)
        if (ritSolid(&shSI[i])) {
            if (k != i) shSI[k] = shSI[i];
            k++;
        } else if (shSI[i].col[3] >= 0.999f) T[m++] = shSI[i];
    SH_PASS = 1;
    RIT = shSI;
    nRIT = k;
    DEPTHP = 1;
    glDrawRet(S, H, a, b);
    if (cutToo && m) {
        RIT = T;
        nRIT = m;
        DEPTHP = 2;
        DEPKEEP = 1;
        glDrawRet(S, H, a, b);
        DEPKEEP = 0;
    }
    SH_PASS = 0;
    DEPTHP = 0;
    RIT = full;
    nRIT = all;
}

/* 붙박이 목록을 빛 카메라로 한 번씩 더 그림 (glDrawRet 은 목록을 비우므로 개수를 되돌림) — 무엇을 어느 칸에 = shPlan */
static void shMap(int w, int h, double zmin, double zmax) {
    shOn = lsOn = 0;
    if ((!OPX_SHADOW && !LSn) || MIRP || !nRIT || !shInit()) {
        shDropOnly();
        return;
    }
    static GLint mx;
    if (!mx) G.GetIntegerv(0x0D33 /* GL_MAX_TEXTURE_SIZE */, &mx);
    shStreamGet(w, h);
    if (!shPlan(zmin, zmax, mx)) {
        shDropOnly();
        return;
    }
    if (shTW != shW || shTH != shH) {
        shTW = shW;
        shTH = shH;
        G.ActiveTexture(GL_TEXTURE0);
        shTexDepth(shT[0], shW, shH);
        G.BindTexture(GL_TEXTURE_2D, shT[1]);
        G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, shW, shH, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        G.BindTexture(GL_TEXTURE_2D, 0);
    }
    double sE[3], sR[3], sU[3], sF[3], sf = C3f, sW = C3W, sH = C3H;
    memcpy(sE, C3E, 24);
    memcpy(sR, C3R, 24);
    memcpy(sU, C3U, 24);
    memcpy(sF, C3F, 24);
    GLint of, sb[4];
    G.GetIntegerv(0x8CA6, &of);
    GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST);
    G.GetIntegerv(GL_SCISSOR_BOX, sb);
    GX.BindFramebuffer(0x8D40, shFbo);
    GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, shT[1], 0);
    GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, shT[0], 0);
    if (GX.CheckFramebufferStatus(0x8D40) == 0x8CD5) {
        GX.ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        G.Enable(GL_SCISSOR_TEST);
        int all = nRIT;
        RItem *full = RIT;
        if (shSIc < all) {
            shSIc = all + 256;
            shSI = jb_realloc(shSI, sizeof(RItem) * shSIc);
        }
        int dep = rtDepOK();
        for (int k = 0; k < nSHV; k++) {
            const ShVw *V = &SHV[k];
            memcpy(C3E, V->E, 24);
            memcpy(C3R, V->R, 24);
            memcpy(C3U, V->U, 24);
            memcpy(C3F, V->F, 24);
            C3f = V->fl;
            C3W = C3H = V->S;
            G.Viewport(V->x, V->y, V->S, V->S);
            GX.Scissor(V->x, V->y, V->S, V->S);
            int n = 0;
            for (int i = 0; i < V->ni; i++) shSI[n++] = full[SHI[V->i0 + i]];
            if (dep) depDraw(n, 1, V->S, V->S, V->n, V->f);
            else {
                RIT = shSI;
                nRIT = n;
                SH_PASS = 1;
                glDrawRet(V->S, V->S, V->n, V->f);
                SH_PASS = 0;
                RIT = full;
                nRIT = all;
            }
            shStream(V, k == 0);
        } /* 매번 흘려 그리는 불투명 삼각형도 그림자를 드리움 */
        GX.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        shOn = SHU[0] > 0;
        lsOn = LSn > 0;
    }
    shDropOnly(); /* 그림자만 드리우는 (화면 밖) 항목은 본 그림에서 뺌 */
    GX.BindFramebuffer(0x8D40, (GLuint)of);
    G.Viewport(0, 0, w, h);
    GX.Scissor(sb[0], sb[1], sb[2], sb[3]);
    if (!sc) G.Disable(GL_SCISSOR_TEST);
    memcpy(C3E, sE, 24);
    memcpy(C3R, sR, 24);
    memcpy(C3U, sU, 24);
    memcpy(C3F, sF, 24);
    C3f = sf;
    C3W = sW;
    C3H = sH;
}
#ifndef JB_WASM
/* 깊이 먼저 깔기: 현실적인 재질 (화소 값이 비쌈) 이 있는 장면은 꽉 찬 것의 깊이를 먼저 그려 가려질 화소의 재질 계산을
 * 없앰 · JDH_NOPREPASS=1 끔 */
static int prePass(int w, int h, double n, double f) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOPREPASS") != NULL;
    if (off || MIRP || nRIT < 2) return 0;
    int pb = 0;
    for (int i = 0; i < nRIT && !pb; i++) pb = RIT[i].pb[0] > 0;
    if (!pb || !rtGLInit() || !rtDepOK()) return 0;
    if (shSIc < nRIT) {
        shSIc = nRIT + 256;
        shSI = jb_realloc(shSI, sizeof(RItem) * shSIc);
    }
    int k = 0;
    for (int i = 0; i < nRIT; i++)
        if (ritSolid(&RIT[i])) shSI[k++] = RIT[i];
    GX.ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    PREP = 1;
    depDraw(k, 0, w, h, n, f);
    PREP = 0;
    G.Disable(GL_POLYGON_OFFSET_FILL);
    GX.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    return 1;
}

/* 색 보정 (dis. · oje. setBright · setContrast · setSaturation · setWarmth · setGamma · setTint · setVignette) —
 * 화면을 베껴 한 번에 고쳐 그림 */
static GLuint cgP, cgT;
static int cgW, cgH, cgOK = -1;

static int cgGL(const ColGrade *C, GLuint fx,
                float t) { /* fx = 색 보정 대신 쓸 프로그램 (oje.setShader) · t = 흐른 초 */
    if (cgOK == 0) return 0;
    if (cgOK < 0) {
        cgOK = 0;
        if (!rtGLInit()) return 0;
        static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
        static const char *F =
            "#version 120\nuniform sampler2D uS; uniform vec4 uVp, uA, uB; uniform vec3 uT;\n"
            "void main() { vec2 uv = (gl_FragCoord.xy - uVp.xy) / uVp.zw; vec3 c = texture2D(uS, uv).rgb * uA.x; "
            "c = (c - 0.5) * uA.y + 0.5;\n"
            "  float l = dot(c, vec3(0.299, 0.587, 0.114)); c = mix(vec3(l), c, uA.z); "
            "c *= vec3(1.0 + 0.2 * uA.w, 1.0 + 0.03 * uA.w, 1.0 - 0.2 * uA.w);\n"
            "  c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / uB.x)); c = mix(c, c * uT, uB.y); "
            "float d = length(uv - 0.5) * 1.41421; c *= 1.0 - uB.z * smoothstep(uB.w, uB.w + 0.6, d);\n"
            "  gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0); }\n";
        cgP = rtProg(VSQ, F, 1);
        if (!cgP) return 0;
        GX.GenTextures(1, &cgT);
        cgOK = 1;
    }
    SDL_RenderFlush(ren);
    GLint vp[4], prog, ab, tb, at;
    G.GetIntegerv(GL_VIEWPORT, vp);
    if (vp[2] < 1 || vp[3] < 1) return 0;
    G.GetIntegerv(GL_CURRENT_PROGRAM, &prog);
    G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &ab);
    G.GetIntegerv(GL_ACTIVE_TEXTURE, &at);
    GLboolean bl = G.IsEnabled(GL_BLEND), dt = G.IsEnabled(GL_DEPTH_TEST), sc = G.IsEnabled(GL_SCISSOR_TEST);
    G.ActiveTexture(GL_TEXTURE0);
    G.GetIntegerv(GL_TEXTURE_BINDING_2D, &tb);
    G.BindTexture(GL_TEXTURE_2D, cgT);
    if (cgW != vp[2] || cgH != vp[3]) {
        G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vp[2], vp[3], 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        cgW = vp[2];
        cgH = vp[3];
    }
    GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vp[0], vp[1], vp[2], vp[3]);
    G.Disable(GL_BLEND);
    G.Disable(GL_DEPTH_TEST);
    G.Disable(GL_SCISSOR_TEST);
    GLuint P = fx ? fx : cgP;
    G.UseProgram(P);
    G.Uniform1i(G.GetUniformLocation(P, "uS"), 0);
    G.Uniform4f(G.GetUniformLocation(P, "uVp"), (float)vp[0], (float)vp[1], (float)vp[2], (float)vp[3]);
    if (fx) {
        G.Uniform1f(G.GetUniformLocation(P, "time"), t);
        G.Uniform2f(G.GetUniformLocation(P, "size"), (float)vp[2], (float)vp[3]);
    } else {
        G.Uniform4f(G.GetUniformLocation(cgP, "uA"), C->b, C->c, C->s, C->w);
        G.Uniform4f(G.GetUniformLocation(cgP, "uB"), C->g, C->tk, C->vk, C->vr);
        G.Uniform3f(G.GetUniformLocation(cgP, "uT"), C->t[0], C->t[1], C->t[2]);
    }
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb);
    G.EnableVertexAttribArray(1);
    G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    G.DrawArrays(GL_TRIANGLES, 0, 3);
    G.DisableVertexAttribArray(1);
    G.BindTexture(GL_TEXTURE_2D, (GLuint)tb);
    G.ActiveTexture((GLenum)at);
    G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)ab);
    G.UseProgram((GLuint)prog);
    if (bl) G.Enable(GL_BLEND);
    if (dt) G.Enable(GL_DEPTH_TEST);
    if (sc) G.Enable(GL_SCISSOR_TEST);
    return 1;
}
#endif
/* 섞기 방식: 1 더하기 · 2 곱하기 · 3 스크린 · 5 빼기 = 고정 섞기 (셰이더가 알파를 미리 곱함) · 4 오버레이 · 6 색만 ·
 * 7 밝기만 = 그리기 전 화면을 복사해 셰이더에서 섞음 */
static int bmSet(int m) {
    if (m <= 0 || m > 7) {
        G.Uniform1i(glUbm, 0);
        return 0;
    }
    if (m == 5 && !glBlendEq) m = 1;
    if ((m == 4 || m >= 6) && !rtGLInit()) m = 0;
    G.Uniform1i(glUbm, m);
    if (!m) return 0;
    if (m == 1) G.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    else if (m == 2) G.BlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
    else if (m == 3) G.BlendFuncSeparate(GL_ONE_MINUS_DST_COLOR, GL_ONE, GL_ZERO, GL_ONE);
    /* GL_FUNC_REVERSE_SUBTRACT = 화면 − 색 */
    else if (m == 5) {
        glBlendEq(0x800B);
        G.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    } else {
        GLint vp[4];
        G.GetIntegerv(GL_VIEWPORT, vp);
        int w = vp[2], h = vp[3];
        if (w < 1 || h < 1) {
            G.Uniform1i(glUbm, 0);
            return 0;
        }
        if (!bmT) GX.GenTextures(1, &bmT);
        G.ActiveTexture(GL_TEXTURE0 + 15);
        G.BindTexture(GL_TEXTURE_2D, bmT);
        if (bmW != w || bmH != h) {
            G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            bmW = w;
            bmH = h;
        }
        GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vp[0], vp[1], w, h);
        G.ActiveTexture(GL_TEXTURE0);
        G.Uniform1i(glUbd, 15);
        G.Uniform2f(glUbv, (float)w, (float)h);
    }
    return m;
}

static void bmReset(void) {
    if (glBlendEq) glBlendEq(0x8006);
    G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

#include "r03p_post.c" /* 화면 후처리 (빛줄기 · 시간 누적 · 초점 · 움직임 · FXAA) */

static void glDraw3(void) {
    impFlushGpu();
    static GLV *VB;
    static int cap;
    int n3 = nT3B * 3;
    /* 측정용: 16 흘려 보내는 삼각형 */
    {
        static int sk = -1;
        if (sk < 0) {
            const char *e = getenv("JDH_GLSKIP");
            sk = e ? atoi(e) : 0;
        }
        if (sk & 16) nT3B = n3 = 0;
    }
    if (cap < n3) {
        cap = n3 + 3072;
        VB = jb_realloc(VB, sizeof(GLV) * cap);
    }
    float zmax = 1, zmin = 1e30f;
    for (int i = 0; i < nT3B; i++) {
        const Tri3 *T = &T3B[T3O[i]];
        GLV *o = &VB[i * 3];
        for (int k = 0; k < 3; k++) {
            o[k].x = T->v[k].position.x;
            o[k].y = T->v[k].position.y;
            o[k].z = T->cz[k];
            memcpy(o[k].c, &T->v[k].color, 4);
            o[k].u = T->v[k].tex_coord.x;
            o[k].v = T->v[k].tex_coord.y;
            memcpy(o[k].f, T->fg[k], 4);
            if (nWAT) {
                double cx = (o[k].x - C3W / 2) * T->cz[k] / C3f, cy = (C3H / 2 - o[k].y) * T->cz[k] / C3f,
                       cz = T->cz[k];
                o[k].wx = (float)(C3E[0] - WO[0] + cx * C3R[0] + cy * C3U[0] + cz * C3F[0]);
                o[k].wy = (float)(C3E[1] + cx * C3R[1] + cy * C3U[1] + cz * C3F[1]);
                o[k].wz = (float)(C3E[2] - WO[2] + cx * C3R[2] + cy * C3U[2] + cz * C3F[2]);
            }
            if (T->cz[k] > zmax) zmax = T->cz[k];
            if (T->cz[k] < zmin) zmin = T->cz[k];
        }
    }
    SDL_RenderFlush(ren);
    GLint prog, abuf, vp[4], atex, tex2, bs[4];
    GLboolean blend = G.IsEnabled(GL_BLEND), dt = G.IsEnabled(GL_DEPTH_TEST), va = G.IsEnabled(GL_VERTEX_ARRAY),
              ca = G.IsEnabled(GL_COLOR_ARRAY), ta = G.IsEnabled(GL_TEXTURE_COORD_ARRAY), dm;
    G.GetIntegerv(GL_CURRENT_PROGRAM, &prog);
    G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &abuf);
    G.GetIntegerv(GL_VIEWPORT, vp);
    G.GetIntegerv(GL_ACTIVE_TEXTURE, &atex);
    G.ActiveTexture(GL_TEXTURE0);
    G.GetIntegerv(GL_TEXTURE_BINDING_2D, &tex2);
    G.GetIntegerv(GL_BLEND_SRC_RGB, &bs[0]);
    G.GetIntegerv(GL_BLEND_DST_RGB, &bs[1]);
    G.GetIntegerv(GL_BLEND_SRC_ALPHA, &bs[2]);
    G.GetIntegerv(GL_BLEND_DST_ALPHA, &bs[3]);
    {
        GLint m;
        G.GetIntegerv(GL_DEPTH_WRITEMASK, &m);
        dm = m ? GL_TRUE : GL_FALSE;
    }
    if (va) G.DisableClientState(GL_VERTEX_ARRAY);
    if (ca) G.DisableClientState(GL_COLOR_ARRAY);
    if (ta) G.DisableClientState(GL_TEXTURE_COORD_ARRAY);
    int w = (int)C3W, h = (int)C3H;
    G.Viewport(0, 0, w, h);
    if (nRIT && RZMAX > zmax) zmax = (float)RZMAX;
    double n = glNear(zmin), f = zmax * 1.05 + 1;
    int ret = nRIT > 0;
    shOn = lsOn = 0;
    /* 거울 그림: 거울이 차지하는 화면 칸만 칠함 (나머지 화소는 본 그림에서 쓰지 않음) · JDH_NOMIRSCISSOR=1 = 전체 */
    GLboolean scW = G.IsEnabled(GL_SCISSOR_TEST);
    int scOn = 0;
    GLint scB[4];
    {
        static int off = -1;
        if (off < 0) off = getenv("JDH_NOMIRSCISSOR") != NULL;
        if (MIRP && MBBon && GX.Scissor && !off) {
            int X0 = (int)floor(MBB[0]) - 2, X1 = (int)ceil(MBB[2]) + 2, Y0 = h - ((int)ceil(MBB[3]) + 2),
                Y1 = h - ((int)floor(MBB[1]) - 2);
            if (X0 < 0) X0 = 0;
            if (Y0 < 0) Y0 = 0;
            if (X1 > w) X1 = w;
            if (Y1 > h) Y1 = h;
            if (X1 > X0 && Y1 > Y0) {
                G.GetIntegerv(GL_SCISSOR_BOX, scB);
                G.Enable(GL_SCISSOR_TEST);
                GX.Scissor(X0, Y0, X1 - X0, Y1 - Y0);
                scOn = 1;
            }
        }
    }
    G.Enable(GL_BLEND);
    G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    G.Enable(GL_DEPTH_TEST);
    G.DepthFunc(GL_LEQUAL);
    pxJit(w, h);
    if (GION) giVals();
    giUp();
    GLuint hdOf = 0;
    hdOn = hdBegin(w, h, &hdOf);
    if (ret) {
        palUp();
        ritSort();
        shMap(w, h, nRIT ? fmin(zmin, RZMIN) : zmin, zmax);
        int pre = prePass(w, h, n, f);
        DEPKEEP = pre;
        glDrawRet(w, h, n, f);
        DEPKEEP = 0;
    }
    nPAL = 0;
    rtLayers();
    int rtg = rtGLFront(w, h, n, f); /* 사실적 투명 앞면 판 (없으면 0) · 겹친 유리는 앞 층 판 */
    G.UseProgram(glProg);
    pxJU(glProg, 1);
    G.Uniform2f(glUvp, (float)w, (float)h);
    G.Uniform4f(glUpj, (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1);
    /* 물 흐림은 셰이더가 픽셀마다 */
    {
        int nw = nWAT > 4 ? 4 : nWAT;
        G.Uniform1i(glUwn, nw);
        G.Uniform1i(glUwu, WUND < 4 ? WUND : -1);
        G.Uniform3f(glUeye, WOF(C3E[0], 0), (float)C3E[1], WOF(C3E[2], 2));
        float wb[16], wl[16], wc[12], wq_[4];
        wqVals(wq_);
        for (int k = 0; k < nw; k++) {
            for (int q = 0; q < 4; q++) wb[k * 4 + q] = (float)(WAT[k][q] - WO[q < 2 ? 0 : 2]);
            wl[k * 4] = (float)WAT[k][4];
            wl[k * 4 + 1] = (float)WAT[k][5];
            wl[k * 4 + 2] = (float)WQ_ON(k);
            wl[k * 4 + 3] = (float)WQK[k][4];
            for (int q = 0; q < 3; q++) wc[k * 3 + q] = (float)(WAT[k][6 + q] / 255);
        }
        if (nw) {
            wqUni(glProg);
            G.Uniform4fv(glUwb, nw, wb);
            G.Uniform4fv(glUwl, nw, wl);
            G.Uniform3fv(glUwc, nw, wc);
        }
    }
    G.Enable(GL_BLEND);
    G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    G.Enable(GL_DEPTH_TEST);
    G.DepthFunc(GL_LEQUAL);
    G.BindBuffer(GL_ARRAY_BUFFER, glVbo);
    if (n3) {
        G.BufferData(GL_ARRAY_BUFFER, sizeof(GLV) * n3, VB, GL_STREAM_DRAW);
        FLC[5] += (long)sizeof(GLV) * n3;
    }
    G.EnableVertexAttribArray(GLA_P);
    G.EnableVertexAttribArray(GLA_C);
    G.EnableVertexAttribArray(GLA_T);
    G.EnableVertexAttribArray(GLA_F);
    G.EnableVertexAttribArray(GLA_W);
    G.VertexAttribPointer(GLA_W, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, wx));
    G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, f));
    G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)0);
    G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, c));
    G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, u));
    G.Uniform2f(glUrtv, (float)w, (float)h);
    G.Uniform1i(glUrtm, 0);
    shUni(glProg);
    giUni(glProg, 1);
    if (GION) {
        float lp[PXN * 4], lc[PXN * 4], ld[PXN * 4];
        int ln = pxLights(lp, lc, ld);
        G.Uniform1i(G.GetUniformLocation(glProg, "uGiN"), ln);
        if (ln) {
            G.Uniform4fv(G.GetUniformLocation(glProg, "uGiLp"), ln, lp);
            G.Uniform4fv(G.GetUniformLocation(glProg, "uGiLc"), ln, lc);
            G.Uniform4fv(G.GetUniformLocation(glProg, "uGiLd"), ln, ld);
        }
    }
    if (shOn || GION) {
        G.Uniform3f(G.GetUniformLocation(glProg, "uCe"), WOF(C3E[0], 0), (float)C3E[1], WOF(C3E[2], 2));
        G.Uniform3f(G.GetUniformLocation(glProg, "uCr"), (float)C3R[0], (float)C3R[1], (float)C3R[2]);
        G.Uniform3f(G.GetUniformLocation(glProg, "uCu"), (float)C3U[0], (float)C3U[1], (float)C3U[2]);
        G.Uniform3f(G.GetUniformLocation(glProg, "uCf"), (float)C3F[0], (float)C3F[1], (float)C3F[2]);
        G.Uniform3f(G.GetUniformLocation(glProg, "uCv"), (float)w, (float)h, (float)C3f);
    }
    int lay = ret ? 0 : 0x7fffffff; /* 붙박이 지형을 그렸으면 깊이는 이미 지움 (같은 층 0) */
    /* 투명체가 있으면: 0 = 불투명 + 투명체 앞면 뒤의 반투명 → 합성 → 1 = 앞면 앞의 반투명 */
    for (int pass = 0; pass < (rtg ? 2 : 1); pass++) {
        /* 뒤 층 유리를 먼저 장면에 합성 → 앞 층 판을 다시 만듦 */
        if (pass) {
            if (RT_LAYERS) {
                RT_LAYER = 1;
                if (rtGLFront(w, h, n, f)) rtGLComp(w, h, n, f);
                RT_LAYER = 0;
                rtGLFront(w, h, n, f);
            }
            rtGLComp(w, h, n, f);
            G.UseProgram(glProg);
            G.BindBuffer(GL_ARRAY_BUFFER, glVbo);
            G.EnableVertexAttribArray(GLA_P);
            G.EnableVertexAttribArray(GLA_C);
            G.EnableVertexAttribArray(GLA_T);
            G.EnableVertexAttribArray(GLA_F);
            G.EnableVertexAttribArray(GLA_W);
            G.VertexAttribPointer(GLA_W, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, wx));
            G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, f));
            G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)0);
            G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, c));
            G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, u));
        }
        for (int i = 0; i < nT3B;) { /* 같은 텍스쳐 · 같은 층 · 같은 깊이 쓰기가 이어지는 동안 한 번에 */
            const Tri3 *T0 = &T3B[T3O[i]];
            SDL_Texture *t = T0->t;
            int L = T0->lay;
            int op = T0->v[0].color.a == 255 && T0->v[1].color.a == 255 && T0->v[2].color.a == 255 && L != 0x30000000 &&
                     !T0->bl,
                cut = op && T0->t && T0->fr == 2;
            int j = i + 1;
            /* 투명체는 따로 (rtGLFront · rtGLComp) · 금속 (sg < 0) 은 여기서도 그림 (텍스쳐 · 빛 = 합성의 바탕색) */
            if (T0->rt && T0->sg >= 0) {
                while (j < nT3B && T3B[T3O[j]].rt && T3B[T3O[j]].sg >= 0) j++;
                i = j;
                continue;
            }
            if (pass && op) {
                i = j;
                continue;
            }
            while (j < nT3B) {
                const Tri3 *T = &T3B[T3O[j]];
                if (T->rt && T->sg >= 0) break;
                if (T->bl != T0->bl) break;
                int o2 = T->v[0].color.a == 255 && T->v[1].color.a == 255 && T->v[2].color.a == 255 &&
                         T->lay != 0x30000000 && !T->bl;
                if (T->t != t || T->lay != L || o2 != op || (o2 && T->fr == 2) != cut || T->gd != T0->gd ||
                    T->df != T0->df)
                    break;
                j++;
            }
            if (L != lay && !pass) {
                G.DepthMask(GL_TRUE);
                G.ClearDepth(1);
                G.Clear(GL_DEPTH_BUFFER_BIT);
                lay = L;
            }
            G.DepthMask(op ? GL_TRUE : GL_FALSE);
            if (T0->gd) {
                G.Enable(GL_POLYGON_OFFSET_FILL);
                G.PolygonOffset(1, 4);
            } else G.Disable(GL_POLYGON_OFFSET_FILL);
            float tw = 1, th = 1;
            if (t) {
                SDL_SetTextureColorMod(t, 255, 255, 255);
                SDL_SetTextureAlphaMod(t, 255);
                if (SDL_GL_BindTexture(t, &tw, &th)) t = NULL;
                else G.UseProgram(glProg);
            }
            /* 밉맵: 화면에서 보이는 크기대로 줄인 단계를 GPU 가 골라 씀 (풀 · 잎도) · 텍스쳐를 처음 쓰거나 다시 구웠을 때
         * 한 번 만듦 */
            if (t) {
                if (SDL_GetTextureUserData(t) != (void *)1) {
                    G.GenerateMipmap(GL_TEXTURE_2D);
                    if (nUMP) umipApply(t);
                    SDL_SetTextureUserData(t, (void *)1);
                    {
                        int qw = 0, qh = 0;
                        SDL_QueryTexture(t, NULL, NULL, &qw, &qh);
                        FLC[1]++;
                        FLC[2] += (long)qw * qh * 4;
                    }
                }
                G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                if (glAniso > 0) G.TexParameterf(GL_TEXTURE_2D, 0x84FE, glAniso);
                int qw = 1, qh = 1;
                SDL_QueryTexture(t, NULL, NULL, &qw, &qh);
                G.Uniform2f(glUtz, (float)qw / (tw > 0 ? tw : 1), (float)qh / (th > 0 ? th : 1));
            }
            G.Uniform1i(glUrtm, rtg && !op ? (pass ? 2 : 1) : 0);
            G.Uniform1i(glUtex, t ? (cut ? 2 : 1) : 0);
            G.Uniform2f(glUts, tw, th);
            G.Uniform1f(glUdf, T0->df / 16.0f);
            int bm = bmSet(T0->bl); /* 섞기 방식 (setBlendMode · setObjBlend · 불꽃 = 더하기) */
            G.DrawArrays(GL_TRIANGLES, i * 3, (j - i) * 3);
            R3_BAT++;
            if (bm) bmReset();
            if (t) SDL_GL_UnbindTexture(t);
            i = j;
        }
    }
    G.Disable(GL_POLYGON_OFFSET_FILL);
    G.DisableVertexAttribArray(GLA_P);
    G.DisableVertexAttribArray(GLA_C);
    G.DisableVertexAttribArray(GLA_T);
    G.DisableVertexAttribArray(GLA_F);
    G.DisableVertexAttribArray(GLA_W);
    dpOK = 0;
    clGL(w, h, n, f);
    aoGL(w, h, n, f);
    pxGL(w, h, n, f);
    blGL(w, h);
    if (hdOn) {
        hdEnd(w, h, hdOf);
        hdOn = 0;
    }
    pxFxaa(w, h);
    G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)abuf);
    G.UseProgram((GLuint)prog);
    G.DepthMask(dm);
    if (!dt) G.Disable(GL_DEPTH_TEST);
    G.BlendFuncSeparate((GLenum)bs[0], (GLenum)bs[1], (GLenum)bs[2], (GLenum)bs[3]);
    if (!blend) G.Disable(GL_BLEND);
    if (va) G.EnableClientState(GL_VERTEX_ARRAY);
    if (ca) G.EnableClientState(GL_COLOR_ARRAY);
    if (ta) G.EnableClientState(GL_TEXTURE_COORD_ARRAY);
    G.ActiveTexture(GL_TEXTURE0);
    G.BindTexture(GL_TEXTURE_2D, (GLuint)tex2);
    G.Viewport(vp[0], vp[1], vp[2], vp[3]);
    G.ActiveTexture((GLenum)atex);
    if (scOn) {
        if (scW) GX.Scissor(scB[0], scB[1], scB[2], scB[3]);
        else G.Disable(GL_SCISSOR_TEST);
    }
}
