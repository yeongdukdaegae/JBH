/* r03c_upload.c — 모델 · 지형 올리기 · 올려 둔 모델 그리기
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#ifndef RT_FRONT
#define RT_FRONT GL_CCW
#endif
/* 거울 그림 = 모두 흘려 보냄 (거울 면으로 자르기 위해) */
static int rtOK(void) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NORETAIN") != NULL;
    static int mr = -1;
    if (mr < 0) mr = getenv("JDH_NOMIRRT") == NULL;
    return GLON && glProg2 && !off && (!MIRP || mr);
}

static unsigned rtUp(unsigned old, const RV *v, int n) {
    if (old) RT_BGEN++;
    GLuint b = old;
    if (!b) G.GenBuffers(1, &b);
    GLint ab;
    G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &ab);
    G.BindBuffer(GL_ARRAY_BUFFER, b);
    G.BufferData(GL_ARRAY_BUFFER, sizeof(RV) * n, v, GL_STATIC_DRAW);
    FLC[3] += (long)sizeof(RV) * n;
    G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)ab);
    return b;
}

static void rtDel(unsigned b) {
    GLuint x = b;
    RT_BGEN++;
    if (x && glProg2) G.DeleteBuffers(1, &x);
}

/* tra.setPoliageMipmap: 밉맵 단계 lv 이하를 사용자 그림으로 (GenerateMipmap 바로 뒤 · 묶인 텍스쳐) */
static void umipApply(SDL_Texture *t) {
    for (int i = 0; i < nUMP; i++) {
        Img *im = UMP[i].im, *u = UMP[i].u;
        if (!(im->tex == t || im->up == t) || !imgLoad(u) || !u->px) continue;
        int W = 0, H = 0;
        SDL_QueryTexture(t, NULL, NULL, &W, &H);
        if (W < 1 || H < 1 || u->w < 1 || u->h < 1) return;
        GLint rl = 0, al = 4;
        G.GetIntegerv(0x0CF2, &rl);
        G.GetIntegerv(GL_UNPACK_ALIGNMENT, &al);
        G.PixelStorei(0x0CF2 /* UNPACK_ROW_LENGTH: SDL 이 남겨 둔 값이면 드라이버가 줄 버퍼 밖을 읽어 멈춤 */, 0);
        G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        for (int L = UMP[i].lv; (W >> L) >= 1 || (H >> L) >= 1; L++) {
            int w = W >> L, h = H >> L;
            if (w < 1) w = 1;
            if (h < 1) h = 1;
            unsigned char *b = jb_alloc((size_t)w * h * 4);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++) { /* 상자 평균으로 줄임 (알파 곱해 섞음) */
                    int x0 = x * u->w / w, x1 = (x + 1) * u->w / w, y0 = y * u->h / h, y1 = (y + 1) * u->h / h;
                    if (x1 <= x0) x1 = x0 + 1;
                    if (y1 <= y0) y1 = y0 + 1;
                    double s[4] = {0, 0, 0, 0};
                    int n = 0;
                    for (int yy = y0; yy < y1 && yy < u->h; yy++)
                        for (int xx = x0; xx < x1 && xx < u->w; xx++) {
                            const unsigned char *c = u->px + ((size_t)yy * u->w + xx) * 4;
                            double a = c[3];
                            s[0] += c[0] * a;
                            s[1] += c[1] * a;
                            s[2] += c[2] * a;
                            s[3] += a;
                            n++;
                        }
                    unsigned char *d = b + ((size_t)y * w + x) * 4;
                    for (int k = 0; k < 3; k++) d[k] = (unsigned char)(s[3] > 0 ? s[k] / s[3] + 0.5 : 0);
                    d[3] = (unsigned char)(n ? s[3] / n + 0.5 : 0);
                }
            G.TexImage2D(GL_TEXTURE_2D, L, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, b);
            free(b);
            if (w == 1 && h == 1) break;
        }
        G.PixelStorei(0x0CF2, rl);
        G.PixelStorei(GL_UNPACK_ALIGNMENT, al);
        return;
    }
}

/* SDL 텍스쳐를 묶고 밉맵 (처음 · 다시 구운 뒤 한 번) */
static void glBindTx(SDL_Texture *t, GLuint prog, GLint utz, float *tw, float *th) {
    SDL_SetTextureColorMod(t, 255, 255, 255);
    SDL_SetTextureAlphaMod(t, 255);
    *tw = *th = 1;
    if (SDL_GL_BindTexture(t, tw, th)) {
        *tw = *th = 0;
        return;
    }
    G.UseProgram(prog);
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
    if (utz >= 0) G.Uniform2f(utz, (float)qw / (*tw > 0 ? *tw : 1), (float)qh / (*th > 0 ? *th : 1));
}

/* tra.setQuality */
static void wqUni(GLuint p) {
    float q[4];
    wqVals(q);
    G.Uniform4f(G.GetUniformLocation(p, "uWq"), q[0], q[1], q[2], q[3]);
    float w[16];
    for (int i = 0; i < 16; i++) w[i] = (float)WQK[i / 4][i % 4];
    G.Uniform4fv(G.GetUniformLocation(p, "uWk"), 4, w);
    float f[96];
    wqWakes(f);
    G.Uniform4fv(G.GetUniformLocation(p, "uWf"), 24, f);
}

static void glWatU(GLuint p) { /* 물 흐림 uniform (두 프로그램 같은 값) */
    int nw = nWAT > 4 ? 4 : nWAT;
    G.Uniform1i(G.GetUniformLocation(p, "uWn"), nw);
    G.Uniform1i(G.GetUniformLocation(p, "uWu"), WUND < 4 ? WUND : -1);
    G.Uniform3f(G.GetUniformLocation(p, "uEye"), WOF(C3E[0], 0), (float)C3E[1], WOF(C3E[2], 2));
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
        wqUni(p);
        G.Uniform4fv(G.GetUniformLocation(p, "uWb"), nw, wb);
        G.Uniform4fv(G.GetUniformLocation(p, "uWl"), nw, wl);
        G.Uniform3fv(G.GetUniformLocation(p, "uWc"), nw, wc);
    }
}

static void(APIENTRY *tdGen)(GLsizei, GLuint *), (APIENTRY * tdDelT)(GLsizei, const GLuint *);

static int tdGL(void) {
    if (!tdGen) {
        *(void **)&tdGen = SDL_GL_GetProcAddress("glGenTextures");
        *(void **)&tdDelT = SDL_GL_GetProcAddress("glDeleteTextures");
    }
    return tdGen && tdDelT && glProg2;
}

static void tdLayUp(TDet *D, int k,
                    const TerLay *L) { /* 겹 그림: 원래 해상도 + CPU 밉맵 (terra.c 가 만든 것) · 되풀이 */
    if (!tdGL()) return;
    G.PixelStorei(0x0CF2 /* UNPACK_ROW_LENGTH (SDL 이 남겨 둠) */, 0);
    G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    G.ActiveTexture(GL_TEXTURE0 + 2);
    if (D->lt[k]) {
        GLuint o = D->lt[k];
        tdDelT(1, &o);
    }
    GLuint t;
    tdGen(1, &t);
    D->lt[k] = t;
    G.BindTexture(GL_TEXTURE_2D, t);
    for (int l = 0; l < L->nm; l++)
        G.TexImage2D(GL_TEXTURE_2D, l, GL_RGBA, L->mw[l], L->mh[l], 0, GL_RGBA, GL_UNSIGNED_BYTE, L->mp[l]);
    G.TexParameteri(GL_TEXTURE_2D, 0x813D /* MAX_LEVEL */, L->nm - 1);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (glAniso > 0) G.TexParameterf(GL_TEXTURE_2D, 0x84FE, glAniso);
    G.BindTexture(GL_TEXTURE_2D, 0);
    G.ActiveTexture(GL_TEXTURE0);
    FLC[1]++;
    FLC[2] += (long)L->w * L->h * 5;
}

static void tdWUp(TDet *D, int x, int y, int w, int h) { /* 몫 그림 (꼭짓점 하나 = 한 텍셀) 의 한 조각만 올림 */
    if (!tdGL()) return;
    G.PixelStorei(0x0CF2, 0);
    G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    G.ActiveTexture(GL_TEXTURE0 + 2);
    for (int q = 0; q < 2; q++) {
        if (!D->wt[q]) {
            GLuint t;
            tdGen(1, &t);
            D->wt[q] = t;
            G.BindTexture(GL_TEXTURE_2D, t);
            G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, D->nx, D->nz, 0, GL_RGBA, GL_UNSIGNED_BYTE, D->wb[q]);
            G.TexParameteri(GL_TEXTURE_2D, 0x813D, 0);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            FLC[2] += (long)D->nx * D->nz * 4;
        } else {
            G.BindTexture(GL_TEXTURE_2D, D->wt[q]);
            G.PixelStorei(0x0CF2 /* UNPACK_ROW_LENGTH */, D->nx);
            G.TexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE,
                            D->wb[q] + ((size_t)y * D->nx + x) * 4);
            G.PixelStorei(0x0CF2, 0);
            FLC[2] += (long)w * h * 4;
        }
    }
    G.BindTexture(GL_TEXTURE_2D, 0);
    G.ActiveTexture(GL_TEXTURE0);
}

static void tdPar(TDet *D) { (void)D; }

static void tdFreeGPU(TDet *D) {
    if (!tdGL()) return;
    for (int k = 0; k < 8; k++)
        if (D->lt[k]) {
            GLuint o = D->lt[k];
            tdDelT(1, &o);
        }
    for (int q = 0; q < 2; q++)
        if (D->wt[q]) {
            GLuint o = D->wt[q];
            tdDelT(1, &o);
        }
}

static void impFlushGpu(void);
static float *IMPI;
static int nIMPI;
static int hdOn; /* 지금 16 비트 판에 그리는 중 */
static void envBind(GLuint p, int i);
static int SH_PASS; /* 그림자 지도를 그리는 중 */
static GLuint palT;
static int palH;

static void palUp(void) { /* 팔레트를 텍스쳐로 (프레임마다) */
    palH = 0;
    if (!nPAL || !tdGL()) return;
    if (!palT) tdGen(1, &palT);
    int H = (nPAL + 1023) / 1024;
    G.ActiveTexture(GL_TEXTURE1);
    G.BindTexture(GL_TEXTURE_2D, palT);
    G.PixelStorei(0x0CF2 /* UNPACK_ROW_LENGTH */, 0);
    G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    G.TexImage2D(GL_TEXTURE_2D, 0, 0x8814 /* GL_RGBA32F */, 1024, H, 0, GL_RGBA, GL_FLOAT, PALB);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    G.BindTexture(GL_TEXTURE_2D, 0);
    G.ActiveTexture(GL_TEXTURE0);
    palH = H;
    FLC[5] += (long)nPAL * 16;
}

static float PXJ[2]; /* 시간 누적 계단 없애기: 이번 프레임의 화소 안 어긋남 (r03p_post.c pxJit) */

static void pxJU(GLuint p, int on) { G.Uniform2f(G.GetUniformLocation(p, "uJt"), on ? PXJ[0] : 0, on ? PXJ[1] : 0); }

static void glDrawRet(int w, int h, double n, double f) { /* 붙박이 지형 조각들 (불투명 · 깊이 씀) */
    rtProgPick();
    G.UseProgram(glProg2);
    GLuint p = glProg2;
    G.Uniform2f(G.GetUniformLocation(p, "uVp"), (float)w, (float)h);
    G.Uniform4f(G.GetUniformLocation(p, "uPj"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1);
    pxJU(p, !SH_PASS && (!DEPTHP || PREP));
    G.Uniform3f(G.GetUniformLocation(p, "uE"), WOF(C3E[0], 0), (float)C3E[1], WOF(C3E[2], 2));
    G.Uniform3f(G.GetUniformLocation(p, "uR"), (float)C3R[0], (float)C3R[1], (float)C3R[2]);
    G.Uniform3f(G.GetUniformLocation(p, "uU"), (float)C3U[0], (float)C3U[1], (float)C3U[2]);
    G.Uniform3f(G.GetUniformLocation(p, "uFw"), (float)C3F[0], (float)C3F[1], (float)C3F[2]);
    G.Uniform1f(G.GetUniformLocation(p, "uFl"), (float)C3f);
    G.Uniform1f(G.GetUniformLocation(p, "uExr"), (float)OJE_EXR);
    G.Uniform3f(G.GetUniformLocation(p, "uExf"), (float)(EXF[0] / 255.0), (float)(EXF[1] / 255.0),
                (float)(EXF[2] / 255.0));
    glWatU(p);
    shUni(p);
    giUni(p, !SH_PASS && !DEPTHP);
    /* (최적화) 거울 그림도 붙박이 — 거울 면 뒤쪽은 화소에서 버림 */
    if (MIRP)
        G.Uniform4f(G.GetUniformLocation(p, "uCp"), (float)MPW[0], (float)MPW[1], (float)MPW[2],
                    (float)(MPW[3] - MPW[0] * WO[0] - MPW[2] * WO[2] + 1e-3));
    else G.Uniform4f(G.GetUniformLocation(p, "uCp"), 0, 0, 0, -1e30f);
    /* 거울 카메라는 좌우가 뒤집혀 감기는 방향도 반대 */
    GLenum FR_ = MIRP ? (RT_FRONT == GL_CCW ? GL_CW : GL_CCW) : RT_FRONT;
    GLint uDf = G.GetUniformLocation(p, "uDf"), uCol = G.GetUniformLocation(p, "uCol"),
          uGn = G.GetUniformLocation(p, "uGn"), uTex = G.GetUniformLocation(p, "uTex"),
          uTs = G.GetUniformLocation(p, "uTs"), uTz = G.GetUniformLocation(p, "uTz");
    /* 광원 오브젝트 · 금속 = 꼭짓점 빛 (JDH_PIXLIGHTS=1 = 화소마다) */
    {
        static int pxl = -1;
        if (pxl < 0) pxl = getenv("JDH_PIXLIGHTS") != NULL;
        G.Uniform1i(G.GetUniformLocation(p, "uVx"), !pxl && !(OPX_LSH && PXON()) && (nLOU > 0 || RT_MTL));
    }
    G.Uniform1i(G.GetUniformLocation(p, "uLon"), nLOU);
    if (nLOU) {
        G.Uniform4fv(G.GetUniformLocation(p, "uLo"), nLOU, LOU);
        G.Uniform4fv(G.GetUniformLocation(p, "uLoC"), nLOU, LOUC);
    }
    GLint uMt = G.GetUniformLocation(p, "uMt");
    float mtB[4] = {0, 0, 0, 0};
    G.Uniform4f(uMt, 0, 0, 0, 0);
    int pbB = 0, pbAnyT = 0;
    GLint uPbV = G.GetUniformLocation(p, "uPbV"), uPb = G.GetUniformLocation(p, "uPb"),
          uPe = G.GetUniformLocation(p, "uPe");
    G.Uniform1f(uPbV, 0);
    G.Uniform1f(G.GetUniformLocation(p, "uHdr"), (float)hdOn);
    G.Uniform1i(G.GetUniformLocation(p, "uEnA"), 12);
    G.Uniform1i(G.GetUniformLocation(p, "uEnB"), 13);
    G.Uniform1i(G.GetUniformLocation(p, "uEnv"), 0);
    int enB_ = -1;
    /* 금속 하늘 · 땅빛 (metalCol 과 같은 값) */
    {
        float R12[12];
        rtReflU(R12);
        G.Uniform3f(G.GetUniformLocation(p, "uMk"), R12[6], R12[7], R12[8]);
        G.Uniform3f(G.GetUniformLocation(p, "uMg"), R12[9], R12[10], R12[11]);
    }
    GLint uMd = G.GetUniformLocation(p, "uMd"), uM = G.GetUniformLocation(p, "uM"),
          uMs = G.GetUniformLocation(p, "uMs"), uMp = G.GetUniformLocation(p, "uMp"),
          uGl = G.GetUniformLocation(p, "uGl"), uSky = G.GetUniformLocation(p, "uSky"),
          uSm = G.GetUniformLocation(p, "uSm"), uUv = G.GetUniformLocation(p, "uUv");
    G.Uniform3f(G.GetUniformLocation(p, "uLt"), (float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2]);
    G.Uniform1f(G.GetUniformLocation(p, "uAmb"), (float)CAM3.amb);
    {
        float lp[PXN * 4], lc[PXN * 4], ld[PXN * 4];
        int ln = pxLights(lp, lc, ld);
        G.Uniform1i(G.GetUniformLocation(p, "uPx"), PXON());
        G.Uniform1i(G.GetUniformLocation(p, "uLn"), ln);
        if (ln) {
            G.Uniform4fv(G.GetUniformLocation(p, "uLp"), ln, lp);
            G.Uniform4fv(G.GetUniformLocation(p, "uLc"), ln, lc);
            G.Uniform4fv(G.GetUniformLocation(p, "uLd"), ln, ld);
        }
    }
    int cull = -1;
    /* 먼저 까는 깊이는 살짝 뒤로 — 묶는 방법이 달라 깊이가 미세하게 어긋나도 본 그리기가 지워지지 않게 */
    G.DepthMask(GL_TRUE);
    G.ClearDepth(1);
    if (!DEPKEEP) G.Clear(GL_DEPTH_BUFFER_BIT);
    G.Disable(GL_POLYGON_OFFSET_FILL);
    if (PREP) {
        G.Enable(GL_POLYGON_OFFSET_FILL);
        G.PolygonOffset(1, 2);
    }
    G.EnableVertexAttribArray(GLA_P);
    G.EnableVertexAttribArray(GLA_C);
    G.EnableVertexAttribArray(GLA_T);
    G.EnableVertexAttribArray(GLA_F);
    /* 바뀐 것만 보냄: 텍스쳐 · 버퍼 (꼭짓점 형식) · 색 · 모드 · 발광 · 하늘 · uv 는 앞 항목과 같으면 건너뜀 */
    /* 인스턴싱: 정렬된 붙박이 모델 중 같은 버퍼 · 텍스쳐 · 잘라내기 · 부드럽게 · 거울이 이어지면 (디더 · 반투명 아님)
     * 한 번에 — 물체마다 값은 인스턴스 속성 (27 float) */
    static int *GRP, *GOF, capGR;
    static float *IB;
    static int capIB;
    int nIB = 0;
    static int noPbI = -1;
    if (noPbI < 0) noPbI = getenv("JDH_NOPBINST") != NULL;
    if (glInsOK) {
        if (capGR < nRIT) {
            capGR = nRIT + 256;
            GRP = jb_realloc(GRP, sizeof(int) * capGR);
            GOF = jb_realloc(GOF, sizeof(int) * capGR);
        }
        for (int i = 0; i < nRIT;) {
            const RItem *R = &RIT[i];
            int j = i + 1;
            if (R->sb) {
            } /* 뼈가 있는 것은 하나씩 */
            /* 그림자 지도 = 모양만 — 재질 · 그림 · 색이 달라도 묶음 */
            else if (SH_PASS && !noPbI && R->md == 1 && !R->cut && R->df == 0)
                while (j < nRIT) {
                    const RItem *Q = &RIT[j];
                    if (Q->md != 1 || Q->sb || Q->cut || Q->buf != R->buf || Q->mir != R->mir || Q->df != 0) break;
                    j++;
                }
            else if (R->md == 1 && R->df == 0 && R->col[3] >= 0.999f && R->mt[3] == 0 && !(noPbI && R->pb[0]))
                while (j < nRIT) {
                    const RItem *Q = &RIT[j];
                    if (Q->md != 1 || Q->sb || !pbSame(Q, R) || Q->mt[3] != 0 || Q->buf != R->buf || Q->t != R->t ||
                        Q->cut != R->cut || Q->smo != R->smo || Q->mir != R->mir || Q->df != 0 || Q->col[3] < 0.999f)
                        break;
                    j++;
                }
            if (j - i < 2) {
                GRP[i] = 1;
                i++;
                continue;
            }
            GRP[i] = j - i;
            GOF[i] = nIB;
            if (capIB < (nIB + j - i) * 27) {
                capIB = (nIB + j - i) * 27 * 2 + 1024;
                IB = jb_realloc(IB, sizeof(float) * capIB);
            }
            for (int k = i; k < j; k++) {
                const RItem *Q = &RIT[k];
                float *o = IB + (size_t)nIB * 27;
                memcpy(o, Q->M, 9 * 4);
                memcpy(o + 9, Q->S, 12);
                memcpy(o + 12, Q->P, 12);
                memcpy(o + 15, Q->col, 16);
                memcpy(o + 19, Q->gl, 12);
                o[22] = Q->sky;
                memcpy(o + 23, Q->uv, 16);
                nIB++;
                if (k > i) GRP[k] = 0;
            }
            i = j;
        }
        if (nIB) {
            G.BindBuffer(GL_ARRAY_BUFFER, glIns);
            G.BufferData(GL_ARRAY_BUFFER, sizeof(float) * 27 * nIB, IB, GL_STREAM_DRAW);
            FLC[5] += (long)sizeof(float) * 27 * nIB;
        }
    }
    GLint uPl = G.GetUniformLocation(p, "uPl");
    if (palH) {
        G.ActiveTexture(GL_TEXTURE1);
        G.BindTexture(GL_TEXTURE_2D, palT);
        G.ActiveTexture(GL_TEXTURE0);
    }
    static GLuint glImpB;
    GLint uIm = G.GetUniformLocation(p, "uIm");
    if (nIMPI) {
        if (!glImpB) G.GenBuffers(1, &glImpB);
        G.BindBuffer(GL_ARRAY_BUFFER, glImpB);
        G.BufferData(GL_ARRAY_BUFFER, sizeof(float) * 6 * nIMPI, IMPI, GL_STREAM_DRAW);
        FLC[5] += (long)sizeof(float) * 6 * nIMPI;
    }
    GLint uTdN = G.GetUniformLocation(p, "uTdN"), uTdB = G.GetUniformLocation(p, "uTdB");
    const TDet *tdB_ = NULL;
    int tdAny = 0;
    G.Uniform1i(uTdN, 0);
    SDL_Texture *tB = NULL;
    int tOK = 0;
    float tw = 1, th = 1;
    unsigned bufB = 0;
    int haveB = 0, mdB = -1, texB = -1;
    float colB[4] = {-1, -1, -1, -1}, gnB = -1, dfB = -99, glB[3] = {-1, -1, -1}, skyB = -1, smB = -1,
          uvB[4] = {-9, -9, -9, -9}, tsB[2] = {-1, -1};
    for (int i = 0; i < nRIT; i++) {
        const RItem *R = &RIT[i];
        SDL_Texture *t = R->t;
        int gn = glInsOK && nIB ? GRP[i] : 1;
        if (gn == 0) continue;
        /* 측정용: 1 지형 · 2 잎 (잘라내기 모델) · 4 불투명 모델 · 8 풀 */
        {
            static int sk = -1;
            if (sk < 0) {
                const char *e = getenv("JDH_GLSKIP");
                sk = e ? atoi(e) : 0;
            }
            if (sk && ((R->md == 0 && (sk & 1)) || (R->md == 1 && R->cut && (sk & 2)) ||
                       (R->md == 1 && !R->cut && (sk & 4)) || (R->md == 2 && (sk & 8))))
                continue;
        }
        if (t != tB) {
            if (tB && tOK) SDL_GL_UnbindTexture(tB);
            tB = t;
            tOK = 0;
            tw = th = 1;
            if (t) {
                glBindTx(t, p, uTz, &tw, &th);
                tOK = tw != 0;
            }
        }
        if (t && !tOK) t = NULL;
        {
            int tm = t ? (R->cut ? 2 : 1) : 0;
            if (tm != texB) {
                G.Uniform1i(uTex, tm);
                texB = tm;
            }
        }
        /* 가까운 땅 직접 칠하기 — 지형이 바뀔 때만 그림 10 장 · 값을 다시 */
        {
            const TDet *D = R->md == 0 && t ? (const TDet *)R->td : NULL;
            if (D != tdB_) {
                G.Uniform1i(uTdN, D ? 1 : 0);
                if (D) {
                    for (int q = 0; q < 10; q++) {
                        G.ActiveTexture(GL_TEXTURE0 + 2 + q);
                        G.BindTexture(GL_TEXTURE_2D, q < 8 ? D->lt[q] : D->wt[q - 8]);
                    }
                    G.ActiveTexture(GL_TEXTURE0);
                    tdAny = 1;
                    G.Uniform4f(G.GetUniformLocation(p, "uTdO"), D->P[0], D->P[1], D->P[2], D->P[3]);
                    {
                        static int dbg = -1;
                        if (dbg < 0) {
                            const char *e = getenv("JDH_TDDBG");
                            dbg = e ? atoi(e) : 0;
                        }
                        G.Uniform4f(G.GetUniformLocation(p, "uTdH"), D->P[4], D->P[5], D->P[6], (float)dbg);
                    }
                    G.Uniform4fv(G.GetUniformLocation(p, "uTdT"), 8, D->P + 8);
                }
                tdB_ = D;
            }
            if (D) G.Uniform1f(uTdB, R->tdb);
        }
        if (R->pb[0] || pbB) {
            int on = R->pb[0] > 0; /* 현실적인 재질: 값 + 그림 3 장 (땅 겹 그림 자리) */
            if (on != pbB) {
                G.Uniform1f(uPbV, (float)on);
                pbB = on;
            }
            if (on && R->en != enB_) {
                enB_ = R->en;
                envBind(p, R->en);
            }
            if (on) {
                G.Uniform4f(uPb, 1, R->pb[1], R->pb[2], R->pb[3]);
                G.Uniform4f(uPe, R->pe[0], R->pe[1], R->pe[2], R->pe[3]);
                for (int q = 0; q < 3; q++)
                    if (R->pt[q]) {
                        float a_, b_;
                        G.ActiveTexture(GL_TEXTURE0 + 2 + q);
                        glBindTx(R->pt[q], p, -1, &a_, &b_);
                        pbAnyT = 1;
                        tdB_ = NULL;
                    }
                G.ActiveTexture(GL_TEXTURE0);
            }
        }
        if (tw != tsB[0] || th != tsB[1]) {
            G.Uniform2f(uTs, tw, th);
            tsB[0] = tw;
            tsB[1] = th;
        }
        if (memcmp(colB, R->col, sizeof colB)) {
            G.Uniform4f(uCol, R->col[0], R->col[1], R->col[2], R->col[3]);
            memcpy(colB, R->col, sizeof colB);
        }
        if (R->gn != gnB) {
            G.Uniform1f(uGn, R->gn);
            gnB = R->gn;
        }
        {
            int mv = gn >= 2 ? 3 : R->sb ? 5 : R->md;
            if (mv != mdB) {
                G.Uniform1i(uMd, mv);
                mdB = mv;
            }
        }
        if (R->df != dfB) {
            G.Uniform1f(uDf, R->df);
            dfB = R->df;
        }
        if (R->md && (float)R->smo != smB) {
            G.Uniform1f(uSm, (float)R->smo);
            smB = (float)R->smo;
        }
        if (memcmp(mtB, R->mt, sizeof mtB)) {
            G.Uniform4f(uMt, R->mt[0], R->mt[1], R->mt[2], R->mt[3]);
            memcpy(mtB, R->mt, sizeof mtB);
        }
        if (R->md && gn < 2) {
            G.UniformMatrix3fv(uM, 1, GL_FALSE, R->M);
            G.Uniform3f(uMs, R->S[0], R->S[1], R->S[2]);
            G.Uniform3f(uMp, R->P[0], R->P[1], R->P[2]);
            if (memcmp(glB, R->gl, sizeof glB)) {
                G.Uniform3f(uGl, R->gl[0], R->gl[1], R->gl[2]);
                memcpy(glB, R->gl, sizeof glB);
            }
            if (R->sky != skyB) {
                G.Uniform1f(uSky, R->sky);
                skyB = R->sky;
            }
            if ((float)R->smo != smB) {
                G.Uniform1f(uSm, (float)R->smo);
                smB = (float)R->smo;
            }
            if (memcmp(uvB, R->uv, sizeof uvB)) {
                G.Uniform4f(uUv, R->uv[0], R->uv[1], R->uv[2], R->uv[3]);
                memcpy(uvB, R->uv, sizeof uvB);
            }
        }
        {
            int c = R->md == 1 ? 1 + R->mir : 0;
            if (c != cull) {
                if (!c) G.Disable(GL_CULL_FACE);
                else {
                    G.Enable(GL_CULL_FACE);
                    G.CullFace(GL_BACK);
                    G.FrontFace(c == 1 ? FR_ : (FR_ == GL_CCW ? GL_CW : GL_CCW));
                }
                cull = c;
            }
        }
        if (!haveB || R->buf != bufB) {
            G.BindBuffer(GL_ARRAY_BUFFER, R->buf);
            bufB = R->buf;
            haveB = 1;
            G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)0);
            G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, l));
            G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)offsetof(RV, u));
            G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, g));
        }
        if (R->col[3] < 0.999f) G.DepthMask(GL_FALSE); /* 새 그림 겹치기 (옛 그림 위 · 같은 깊이) */
        /* 먼 나무 한 번에: iP · iS (자리 · 배율 · 회전) 만 · 두 번 (가까운 칸 · 이웃 칸 디더) */
        if (R->md == 4) {
            G.BindBuffer(GL_ARRAY_BUFFER, glImpB);
            bufB = 0;
            haveB = 0;
            G.EnableVertexAttribArray(GLI[4]);
            G.VertexAttribPointer(GLI[4], 3, GL_FLOAT, GL_FALSE, 24, (void *)(size_t)(R->io * 24));
            G.VertexAttribDivisor(GLI[4], 1);
            G.EnableVertexAttribArray(GLI[3]);
            G.VertexAttribPointer(GLI[3], 3, GL_FLOAT, GL_FALSE, 24, (void *)(size_t)(R->io * 24 + 12));
            G.VertexAttribDivisor(GLI[3], 1);
            G.BindBuffer(GL_ARRAY_BUFFER, R->buf);
            G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)0);
            G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, l));
            G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)offsetof(RV, u));
            G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, g));
            if (dfB != 0) {
                G.Uniform1f(uDf, 0);
                dfB = 0;
            }
            for (int pass = 0; pass < 2; pass++) {
                G.Uniform4f(uIm, R->im[0], R->im[1], R->im[2], (float)pass);
                G.DrawArraysInstanced(GL_TRIANGLES, 0, R->n, R->ni);
                R3_BAT++;
                R3_INST += R->ni;
            }
            G.VertexAttribDivisor(GLI[4], 0);
            G.DisableVertexAttribArray(GLI[4]);
            G.VertexAttribDivisor(GLI[3], 0);
            G.DisableVertexAttribArray(GLI[3]);
            continue;
        }
        if (gn >= 2) {
            static const int SZ[8] = {3, 3, 3, 3, 3, 4, 4, 4}, OF[8] = {0, 3, 6, 9, 12, 15, 19, 23};
            G.BindBuffer(GL_ARRAY_BUFFER, glIns);
            for (int q = 0; q < 8; q++) {
                G.EnableVertexAttribArray(GLI[q]);
                G.VertexAttribPointer(GLI[q], SZ[q], GL_FLOAT, GL_FALSE, 27 * 4,
                                      (void *)(size_t)((GOF[i] * 27 + OF[q]) * 4));
                G.VertexAttribDivisor(GLI[q], 1);
            }
            G.DrawArraysInstanced(GL_TRIANGLES, 0, R->n, gn);
            R3_BAT++;
            R3_INST += gn;
            R3_BK[0]++;
            for (int q = 0; q < 8; q++) {
                G.VertexAttribDivisor(GLI[q], 0);
                G.DisableVertexAttribArray(GLI[q]);
            }
        } else if (R->sb) {
            G.Uniform2f(uPl, (float)R->pal, (float)palH);
            G.BindBuffer(GL_ARRAY_BUFFER, R->sb);
            G.EnableVertexAttribArray(GLI[5]);
            G.VertexAttribPointer(GLI[5], 4, GL_UNSIGNED_SHORT, GL_FALSE, sizeof(RV), (void *)0);
            G.EnableVertexAttribArray(GLI[7]);
            G.VertexAttribPointer(GLI[7], 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)8);
            G.DrawArrays(GL_TRIANGLES, 0, R->n);
            R3_BAT++;
            R3_BK[1]++;
            G.DisableVertexAttribArray(GLI[5]);
            G.DisableVertexAttribArray(GLI[7]);
        } else {
            G.DrawArrays(GL_TRIANGLES, 0, R->n);
            R3_BAT++;
            R3_BK[R->md == 1 ? 1 : R->md == 2 ? 2 : 3]++;
        }
        if (R->col[3] < 0.999f) G.DepthMask(GL_TRUE);
    }
    if (tB && tOK) SDL_GL_UnbindTexture(tB);
    if (palH) {
        G.ActiveTexture(GL_TEXTURE1);
        G.BindTexture(GL_TEXTURE_2D, 0);
        G.ActiveTexture(GL_TEXTURE0);
    }
    if (pbAnyT) {
        for (int q = 0; q < 3; q++) {
            G.ActiveTexture(GL_TEXTURE0 + 2 + q);
            G.BindTexture(GL_TEXTURE_2D, 0);
            G.Disable(GL_TEXTURE_2D);
        }
        G.ActiveTexture(GL_TEXTURE0);
    }
    G.Uniform1f(uPbV, 0);
    if (tdAny) {
        for (int q = 0; q < 10; q++) {
            G.ActiveTexture(GL_TEXTURE0 + 2 + q);
            G.BindTexture(GL_TEXTURE_2D, 0);
        }
        G.ActiveTexture(GL_TEXTURE0);
    }
    G.Uniform1i(uTdN, 0);
    G.DisableVertexAttribArray(GLA_F);
    G.Disable(GL_CULL_FACE);
    G.FrontFace(GL_CCW);
    G.Uniform4f(uMt, 0, 0, 0, 0);
    G.Uniform1i(uMd, 0);
    G.Uniform1f(uDf, 0);
    FL_RIT = nRIT;
    nRIT = 0;
}
