/* render/r03i_giup.c — 간접광 격자를 GPU 에 올리고 셰이더에 값을 넘김
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
static GLuint giTex;

/* 바뀐 줄만 올림 (줄 둘 = 띠 하나) */
static void giUp(void) {
    if (!GION || !GIA) return;
    int nw = !giTex;
    if (nw) G.GenTextures(1, &giTex);
    G.ActiveTexture(GL_TEXTURE0);
    GLint tb, rl = 0, al = 4;
    G.GetIntegerv(GL_TEXTURE_BINDING_2D, &tb);
    G.GetIntegerv(0x0CF2, &rl);
    G.GetIntegerv(GL_UNPACK_ALIGNMENT, &al);
    G.PixelStorei(0x0CF2, 0);
    G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    G.BindTexture(GL_TEXTURE_2D, giTex);
    if (nw) {
        G.TexImage2D(GL_TEXTURE_2D, 0, 0x881A, GI_W, GI_H, 0, GL_RGBA, GL_FLOAT, GIA);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else
        for (int b = 0; b < GI_RT / 2; b++) {
            if (!GIUP[b * 2] && !GIUP[b * 2 + 1]) continue;
            int y[2] = {b * GI_TD, GI_HD + b * GI_TI}, h[2] = {GI_TD, GI_TI};
            for (int k = 0; k < 2; k++)
                G.TexSubImage2D(GL_TEXTURE_2D, 0, 0, y[k], GI_W, h[k], GL_RGBA, GL_FLOAT,
                                GIA + (size_t)y[k] * GI_W * 4);
        }
    memset(GIUP, 0, sizeof GIUP);
    G.PixelStorei(0x0CF2, rl);
    G.PixelStorei(GL_UNPACK_ALIGNMENT, al);
    G.BindTexture(GL_TEXTURE_2D, (GLuint)tb);
}

static GLuint giSS(void);
static void giVals(void);

static void giUni(GLuint p, int on) { /* 지금 쓰는 프로그램에 */
    on = on && GION && giTex;
    G.Uniform1i(G.GetUniformLocation(p, "uGiT"), GI_UNIT);
    G.Uniform1i(G.GetUniformLocation(p, "uGiS"), GI_UNIT + 1);
    G.Uniform1i(G.GetUniformLocation(p, "uGiOn"), on);
    if (!on) return;
    GIU[4 * 4 + 3] = !MIRP && giSS() ? 1.0f : 0.0f;
    G.Uniform4fv(G.GetUniformLocation(p, "uGi"), 11, GIU);
    G.ActiveTexture(GL_TEXTURE0 + GI_UNIT + 1);
    G.BindTexture(GL_TEXTURE_2D, giSS());
    G.ActiveTexture(GL_TEXTURE0 + GI_UNIT);
    G.BindTexture(GL_TEXTURE_2D, giTex);
    G.ActiveTexture(GL_TEXTURE0);
}
