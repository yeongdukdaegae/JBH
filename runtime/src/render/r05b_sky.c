/* render/r05b_sky.c — 하늘 · 시간대 (tra.setSun / tra.setMoon)
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀)
 *   하늘 = 3D 보다 먼저 SDL 로 그리는 그러데이션 격자 (GL · WebGL · 기본 그리기 모두 같은 길) + 해 · 달 원반 + 밤 별
 *   빛 = 해 (낮) 또는 달 (밤) 쪽 방향 · 세기는 높이에 따라 → CAM3.light 길이와 CAM3.amb 로 (모든 그리기 자리가 같은
 *     식을 쓰므로 한곳에서)
 *   안개 · 배경색 = 보는 쪽 지평선 색 */
/* 사용자 빛 (oje.setLight · setAmbient) 과 하늘이 넣은 값 */
static double SKY_UL[3], SKY_UA, SKY_EL[3], SKY_EA;
static int SKY_SAVED;

/* 각 0 = 동쪽 지평선 · 90 = 가장 높이 · 180 = 서쪽 · 180 ~ 360 = 지평선 아래 (밤) · 길은 남쪽으로 25° 기움 */
static void skyDir(const SkyBody *b, double *d) {
    double a = b->ang * D2R, t = 25 * D2R;
    d[0] = cos(a);
    d[1] = sin(a) * cos(t);
    d[2] = sin(a) * sin(t);
}

static double skySm(double a, double b, double x) {
    double t = (x - a) / (b - a);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}

static int skyOnNow(void) { return SKY_SUN.on || SKY_MOON.on; }

static double SKY_S[3], SKY_M[3], SKY_DAY; /* 이번 프레임 해 · 달 방향 · 낮 정도 */

static void skyCol(const double *d, double *c) { /* 보는 방향 d (단위) 의 하늘색 (0 ~ 255) */
    double sE = SKY_SUN.on ? SKY_S[1] : -1, dk = SKY_DAY;
    double zen[3], hor[3];
    static const double DZ[3] = {58, 115, 205}, DH[3] = {175, 205, 235}, NZ[3] = {6, 10, 24}, NH[3] = {18, 26, 48},
                        SS[3] = {240, 150, 90};
    for (int q = 0; q < 3; q++) {
        zen[q] = NZ[q] + (DZ[q] - NZ[q]) * dk;
        hor[q] = NH[q] + (DH[q] - NH[q]) * dk;
    }
    if (SKY_SUN.on) { /* 해 질 녘 · 동틀 녘: 해 쪽 지평선이 붉음 */
        double ss = skySm(-0.18, 0.0, sE) * (1 - skySm(0.06, 0.32, sE)), hx = d[0], hz = d[2],
               hl = sqrt(hx * hx + hz * hz), sx = SKY_S[0], sz = SKY_S[2], sl = sqrt(sx * sx + sz * sz);
        double ws = hl > 1e-6 && sl > 1e-6 ? 0.25 + 0.75 * fmax(0, (hx * sx + hz * sz) / (hl * sl)) : 0.5;
        ws *= ws;
        for (int q = 0; q < 3; q++) {
            hor[q] += (SS[q] - hor[q]) * ss * ws;
            zen[q] += (SS[q] * 0.35 - zen[q]) * ss * ws * 0.25;
        }
    }
    double e = d[1];
    if (e >= 0) {
        double t = pow(e, 0.45);
        for (int q = 0; q < 3; q++) c[q] = hor[q] + (zen[q] - hor[q]) * t;
    }
    /* 지평선 아래: 조금 어둡게 (땅 쪽) */
    else {
        double t = skySm(0, 0.35, -e);
        for (int q = 0; q < 3; q++) c[q] = hor[q] * (1 - 0.35 * t);
    }
    if (SKY_SUN.on && sE > -0.2) { /* 해 둘레 빛무리 */
        double g = fmax(0, dot3(d, SKY_S)), k = (1 - skySm(-0.2, 0.0, -sE)) * SKY_SUN.str;
        double h = pow(g, 12) * 0.35 + pow(g, 200) * 0.6;
        static const double HC[3] = {255, 235, 200};
        for (int q = 0; q < 3; q++) c[q] += HC[q] * h * fmin(1.5, k);
    }
    for (int q = 0; q < 3; q++) c[q] = fmin(255, fmax(0, c[q]));
}

static void skyScreenDir(double x, double y, double *d) {
    for (int q = 0; q < 3; q++) d[q] = C3F[q] + (x - C3W / 2) / C3f * C3R[q] + (C3H / 2 - y) / C3f * C3U[q];
    norm3(d);
}

static Img *skyImg(const char *path) { /* 해 · 달 그림 (프로젝트 파일 · terra/ 내장) */
    static char **P;
    static Img **I;
    static int n, cap;
    for (int i = 0; i < n; i++)
        if (!strcmp(P[i], path)) return I[i];
    int w, h, f = 0;
    Img *im = rd_image(path, &w, &h, &f);
    if (f || !imgLoad(im)) im = NULL;
    if (n == cap) {
        cap = cap ? cap * 2 : 8;
        P = jb_realloc(P, sizeof *P * cap);
        I = jb_realloc(I, sizeof *I * cap);
    }
    P[n] = jb_strdup(path);
    I[n] = im;
    n++;
    return im;
}

/* 원반: 화면에 붙인 원 (반지름 = 보이는 각) · 그림 없으면 가장자리가 부드러운 원 */
static void skyBodyDraw(const SkyBody *b, const double *dir, const double *col, double alpha) {
    double cz = dot3(dir, C3F);
    if (cz <= 0.02 || alpha <= 0.01) return;
    double sx = C3W / 2 + C3f * dot3(dir, C3R) / cz, sy = C3H / 2 - C3f * dot3(dir, C3U) / cz,
           r = C3f * tan(fmax(0.05, b->rad) * D2R);
    if (sx < -r * 3 || sy < -r * 3 || sx > C3W + r * 3 || sy > C3H + r * 3) return;
    Uint8 A = (Uint8)fmin(255, alpha * 255);
    SDL_Texture *t = NULL;
    if (b->tex[0]) {
        Img *im = skyImg(b->tex);
        if (im) t = imgTex(im);
    }
    if (t) {
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(t, A);
        SDL_SetTextureColorMod(t, 255, 255, 255);
        SDL_FRect R = {(float)(sx - r), (float)(sy - r), (float)(2 * r), (float)(2 * r)};
        SDL_RenderCopyF(ren, t, NULL, &R);
        SDL_SetTextureAlphaMod(t, 255);
        return;
    }

    enum { N = 48 };

    SDL_Vertex V[N * 2 + 1];
    int I[N * 9], ni = 0;
    V[0].position.x = (float)sx;
    V[0].position.y = (float)sy;
    V[0].color = (SDL_Color){(Uint8)col[0], (Uint8)col[1], (Uint8)col[2], A};
    for (int k = 0; k < N; k++) {
        double a = k * 2 * M_PI / N, cs = cos(a), sn = sin(a);
        SDL_Vertex *in = &V[1 + k], *out = &V[1 + N + k];
        in->position.x = (float)(sx + cs * r);
        in->position.y = (float)(sy + sn * r);
        in->color = V[0].color;
        out->position.x = (float)(sx + cs * (r + 1.6));
        out->position.y = (float)(sy + sn * (r + 1.6));
        out->color = V[0].color;
        out->color.a = 0;
        int k2 = (k + 1) % N;
        I[ni++] = 0;
        I[ni++] = 1 + k;
        I[ni++] = 1 + k2;
        I[ni++] = 1 + k;
        I[ni++] = 1 + N + k;
        I[ni++] = 1 + N + k2;
        I[ni++] = 1 + k;
        I[ni++] = 1 + N + k2;
        I[ni++] = 1 + k2;
    }
    SDL_RenderGeometry(ren, NULL, V, N * 2 + 1, I, ni);
}

/* 이번 프레임: 해 · 달 방향 · 낮 정도 · 빛 (CAM3) · 안개색 (EXF) — render3dIn 맨 앞 (카메라 축을 정한 뒤) */
static void skyFrame(void) {
    if (!skyOnNow()) {
        if (SKY_SAVED) {
            memcpy(CAM3.light, SKY_UL, sizeof SKY_UL);
            CAM3.amb = SKY_UA;
            SKY_SAVED = 0;
        }
        return;
    }
    /* 사용자가 빛을 바꿈 → 새 바탕 */
    if (!SKY_SAVED || memcmp(CAM3.light, SKY_EL, sizeof SKY_EL) || CAM3.amb != SKY_EA) {
        memcpy(SKY_UL, CAM3.light, sizeof SKY_UL);
        SKY_UA = CAM3.amb;
        SKY_SAVED = 1;
    }
    if (SKY_SUN.on) skyDir(&SKY_SUN, SKY_S);
    else {
        SKY_S[0] = 0;
        SKY_S[1] = -1;
        SKY_S[2] = 0;
    }
    if (SKY_MOON.on) skyDir(&SKY_MOON, SKY_M);
    else {
        SKY_M[0] = 0;
        SKY_M[1] = -1;
        SKY_M[2] = 0;
    }
    SKY_DAY = SKY_SUN.on ? skySm(-0.12, 0.25, SKY_S[1]) : 0;
    double sK = SKY_SUN.on ? SKY_SUN.str * skySm(-0.08, 0.12, SKY_S[1]) : 0,
           mK = SKY_MOON.on ? SKY_MOON.str * 0.35 * skySm(-0.05, 0.1, SKY_M[1]) * (1 - fmin(1, sK)) : 0;
    const double *L = sK >= mK ? SKY_S : SKY_M;
    double ld[3] = {L[0], fmax(0.03, L[1]), L[2]};
    norm3(ld);
    /* 원래 식 amb + (1 − amb)·n·L 그대로: 전체 밝기 K 배 = 주변광 K·ua · 방향광 길이 s */
    double K = fmin(1.6, sK + mK + 0.08), ua = SKY_UA, ae = fmin(0.95, K * ua),
           s = (1 - ae) > 1e-6 ? K * (1 - ua) / (1 - ae) : 0;
    s = fmin(s, 3.0);
    for (int q = 0; q < 3; q++) CAM3.light[q] = ld[q] * fmax(s, 1e-4);
    CAM3.amb = ae;
    {
        static int qz;
        double old[3];
        memcpy(old, SKY_EL, sizeof old);
        memcpy(SKY_EL, CAM3.light, sizeof SKY_EL);
        SKY_EA = CAM3.amb;
        (void)qz;
        (void)old;
    }
    double hd[3] = {C3F[0], 0.03, C3F[2]};
    if (dot3(hd, hd) < 1e-6) hd[0] = 1;
    norm3(hd);
    double hc[3];
    skyCol(hd, hc);
    for (int q = 0; q < 3; q++) EXF[q] = (int)lrint(hc[q]); /* 안개 = 보는 쪽 지평선 색 */
}

static void skyDraw(void) { /* 하늘 그러데이션 + 별 + 해 · 달 (3D 보다 먼저) */
    if (!skyOnNow()) return;

    enum { GX_ = 24, GY_ = 16 };

    static SDL_Vertex V[(GX_ + 1) * (GY_ + 1)];
    static int I[GX_ * GY_ * 6];
    int ni = 0;
    for (int j = 0; j <= GY_; j++)
        for (int i = 0; i <= GX_; i++) {
            double x = C3W * i / GX_, y = C3H * j / GY_, d[3], c[3];
            skyScreenDir(x, y, d);
            skyCol(d, c);
            SDL_Vertex *v = &V[j * (GX_ + 1) + i];
            v->position.x = (float)x;
            v->position.y = (float)y;
            v->color = (SDL_Color){(Uint8)c[0], (Uint8)c[1], (Uint8)c[2], 255};
            v->tex_coord.x = v->tex_coord.y = 0;
        }
    for (int j = 0; j < GY_; j++)
        for (int i = 0; i < GX_; i++) {
            int a = j * (GX_ + 1) + i;
            I[ni++] = a;
            I[ni++] = a + 1;
            I[ni++] = a + GX_ + 1;
            I[ni++] = a + 1;
            I[ni++] = a + GX_ + 2;
            I[ni++] = a + GX_ + 1;
        }
    SDL_RenderGeometry(ren, NULL, V, (GX_ + 1) * (GY_ + 1), I, ni);
    double night = 1 - SKY_DAY;
    if (night > 0.05) { /* 별: 고정된 방향 (하늘 위쪽 반) */
        static float SD[420][4];
        static int sInit;
        if (!sInit) {
            unsigned s = 12345u;
            for (int k = 0; k < 420; k++) {
                double v[3];
                do {
                    for (int q = 0; q < 3; q++) {
                        s = s * 1664525u + 1013904223u;
                        v[q] = (s >> 8) / 8388608.0 - 1;
                    }
                } while (dot3(v, v) > 1 || dot3(v, v) < 0.01);
                norm3(v);
                if (v[1] < 0) v[1] = -v[1];
                s = s * 1664525u + 1013904223u;
                SD[k][0] = (float)v[0];
                SD[k][1] = (float)v[1];
                SD[k][2] = (float)v[2];
                SD[k][3] = (float)(0.3 + 0.7 * ((s >> 8) / 16777216.0));
            }
            sInit = 1;
        }
        for (int k = 0; k < 420; k++) {
            double d[3] = {SD[k][0], SD[k][1], SD[k][2]}, cz = dot3(d, C3F);
            if (cz <= 0.05) continue;
            double sx = C3W / 2 + C3f * dot3(d, C3R) / cz, sy = C3H / 2 - C3f * dot3(d, C3U) / cz;
            if (sx < 0 || sy < 0 || sx >= C3W || sy >= C3H) continue;
            double a = night * SD[k][3] * skySm(0.02, 0.2, d[1]);
            if (a < 0.05) continue;
            SDL_SetRenderDrawColor(ren, 255, 250, 235, (Uint8)(a * 255));
            SDL_FRect R = {(float)sx, (float)sy, SD[k][3] > 0.85f ? 2.f : 1.3f, SD[k][3] > 0.85f ? 2.f : 1.3f};
            SDL_RenderFillRectF(ren, &R);
        }
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    }
    if (SKY_MOON.on) {
        static const double MC[3] = {225, 230, 240};
        skyBodyDraw(&SKY_MOON, SKY_M, MC, skySm(-0.03, 0.04, SKY_M[1]) * (1 - 0.75 * SKY_DAY));
    }
    if (SKY_SUN.on) {
        double e = SKY_S[1], wm = skySm(0, 0.35, e);
        double SC[3] = {255, 170 + 80 * wm, 110 + 130 * wm};
        skyBodyDraw(&SKY_SUN, SKY_S, SC, skySm(-0.03, 0.03, e));
    }
}

/* 구름층 (tra.setCloud) — 높이 y 의 평면을 아래에서 봄 · 화면 1/3 해상도로 시선마다 평면과 만나는 점의 그림 (이음매
 *   없이 되풀이) 을 찍고 늘려 그림
 *   그림 한 장 = 구름 높이 (카메라 위) 의 3 배 · 방향 × 빠르기 × 게임 시계로 흐름 · 지평선 쪽은 옅어지고 하늘 ·
 *     안개색에 섞임 · 해 · 달이 있으면 낮 · 노을 · 밤을 따름 */
static SDL_Texture *CLT;
static int CLW, CLH;
static unsigned char *CLB;

typedef struct {
    const unsigned char *P;
    int iw, ih, W, H, sky;
    double fx, fy, T, ox, oz, R, dh, lit, tw;
} CloudJob;

static void cloudRows(void *cx, int y0, int y1) {
    const CloudJob *J = cx;

    enum { SX = 32 };

    for (int y = y0; y < y1; y++) {
        unsigned char *o = CLB + (size_t)y * J->W * 4;
        double sy = (y + 0.5) * J->fy;
        double d0[3], d1[3];
        skyScreenDir(0.5 * J->fx, sy, d0);
        skyScreenDir((J->W - 0.5) * J->fx, sy, d1);
        if (d0[1] <= 0.002 && d1[1] <= 0.002) {
            memset(o, 0, (size_t)J->W * 4);
            continue;
        } /* 줄 전체가 지평선 아래 */
        double SCs[64][3];
        int ns = 0; /* 섞을 하늘색: 줄마다 SX 픽셀 간격으로만 계산 (잇기) */
        for (int k = 0; k * SX <= J->W + SX && k < 64; k++, ns++) {
            double d[3], sxp = fmin(J->W, k * SX) * J->fx;
            skyScreenDir(sxp, sy, d);
            if (d[1] < 0.003) d[1] = 0.003;
            if (J->sky) skyCol(d, SCs[k]);
            else
                for (int q = 0; q < 3; q++) SCs[k][q] = EXF[q];
        }
        double bx[3], ex[3];
        skyScreenDir(0, sy, bx);
        for (int q = 0; q < 3; q++) bx[q] = C3F[q] + (0 - C3W / 2) / C3f * C3R[q] + (C3H / 2 - sy) / C3f * C3U[q];
        for (int q = 0; q < 3; q++) ex[q] = J->fx / C3f * C3R[q];
        for (int x = 0; x < J->W; x++, o += 4) {
            double d[3];
            for (int q = 0; q < 3; q++) d[q] = bx[q] + (x + 0.5) * ex[q];
            double l = 1 / sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            d[0] *= l;
            d[1] *= l;
            d[2] *= l;
            if (d[1] <= 0.002) {
                o[0] = o[1] = o[2] = o[3] = 0;
                continue;
            }
            double t = J->dh / d[1];
            if (t > J->R) {
                o[3] = 0;
                continue;
            }
            double u = (C3E[0] + d[0] * t - J->ox) / J->T * J->iw, v = (C3E[2] + d[2] * t - J->oz) / J->T * J->ih;
            u -= floor(u / J->iw) * J->iw;
            v -= floor(v / J->ih) * J->ih;
            int x0 = (int)u, y0_ = (int)v;
            double ax = u - x0, ay = v - y0_;
            x0 %= J->iw;
            y0_ %= J->ih;
            int x1 = (x0 + 1) % J->iw, y1_ = (y0_ + 1) % J->ih;
            const unsigned char *A = J->P + ((size_t)y0_ * J->iw + x0) * 4, *B = J->P + ((size_t)y0_ * J->iw + x1) * 4,
                                *C = J->P + ((size_t)y1_ * J->iw + x0) * 4, *D = J->P + ((size_t)y1_ * J->iw + x1) * 4;
            double al = ((A[3] * (1 - ax) + B[3] * ax) * (1 - ay) + (C[3] * (1 - ax) + D[3] * ax) * ay) / 255 *
                        skySm(0.0, 0.10, d[1]) * (1 - skySm(J->R * 0.45, J->R, t));
            if (al < 0.004) {
                o[3] = 0;
                continue;
            }
            double hz = (1 - skySm(0.0, 0.28, d[1])) * 0.75, fk = (x + 0.5) / SX;
            int k0 = (int)fk;
            if (k0 >= ns - 1) k0 = ns - 2;
            double fr = fk - k0;
            for (int q = 0; q < 3; q++) {
                double c = ((A[q] * (1 - ax) + B[q] * ax) * (1 - ay) + (C[q] * (1 - ax) + D[q] * ax) * ay) * J->lit,
                       sc = SCs[k0][q] * (1 - fr) + SCs[k0 + 1][q] * fr;
                if (J->tw > 0) c = c * (1 - J->tw) + sc * 1.15 * J->tw;
                c = c * (1 - hz) + sc * hz;
                o[q] = (unsigned char)(c < 0 ? 0 : c > 255 ? 255 : c);
            }
            o[3] = (unsigned char)fmin(255, al * 255 + 0.5);
        }
    }
}

static void cloudDraw(void) {
    if (!SKY_CLOUD.on || SKY_CLOUD.ult || getenv("JDH_NOCLOUD")) return;
    Img *im = skyImg(cloudFlat());
    if (!im || !imgLoad(im) || !im->px || im->w < 2 || im->h < 2) return;
    double dh = SKY_CLOUD.h - C3E[1];
    if (dh <= 0.5) return; /* 구름 위에서는 그리지 않음 */
    int W = C3W / 3, H = C3H / 3;
    if (W > 480) {
        H = H * 480 / W;
        W = 480;
    }
    if (W < 32 || H < 18) return;
    if (!CLT || W != CLW || H != CLH) {
        if (CLT) SDL_DestroyTexture(CLT);
        CLT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H);
        CLW = W;
        CLH = H;
        free(CLB);
        CLB = jb_alloc((size_t)W * H * 4);
        if (!CLT) return;
        SDL_SetTextureBlendMode(CLT, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(CLT, SDL_ScaleModeLinear);
    }
    CloudJob J;
    J.P = im->px;
    J.iw = im->w;
    J.ih = im->h;
    J.W = W;
    J.H = H;
    J.fx = (double)C3W / W;
    J.fy = (double)C3H / H;
    J.dh = dh;
    double s = perf_now() / 1000.0;
    J.T = fmax(30, 3 * dh);
    J.ox = SKY_CLOUD.dir[0] * SKY_CLOUD.rate * s;
    J.oz = SKY_CLOUD.dir[1] * SKY_CLOUD.rate * s;
    J.R = 40 * dh;
    J.sky = skyOnNow();
    J.lit = J.sky ? 0.30 + 0.70 * SKY_DAY : 1;
    J.tw = 0; /* 노을 섞기 */
    if (J.sky && SKY_SUN.on) J.tw = skySm(-0.18, 0.0, SKY_S[1]) * (1 - skySm(0.06, 0.32, SKY_S[1])) * 0.55;
    jb_pfor(H, cloudRows, &J, 24);
    SDL_UpdateTexture(CLT, NULL, CLB, W * 4);
    SDL_FRect Rr = {0, 0, (float)C3W, (float)C3H};
    SDL_RenderCopyF(ren, CLT, NULL, &Rr);
}
