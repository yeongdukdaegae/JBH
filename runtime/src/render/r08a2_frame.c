/* r08a2_frame.c — 한 프레임의 3D · 편집 손잡이 · 오버레이
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* oje.setAntiAliasing(true): 3D 를 가로 · 세로 2 배 판에 그린 뒤 줄여서 (선형 = 2×2 평균) 화면에 — 모서리 계단이
 * 부드러워짐 */
static void render3dB(DrawList *dl) {
#ifndef JB_WASM /* HTML · APK 는 WebGL 이 이미 안티에일리어싱 (antialias: true) */
    /* GLManager 는 잠시 그대로 (판에 깊이 버퍼가 없음) */
    if (OJE_AA && !GLON && gfx_oje() && SDL_RenderTargetSupported(ren)) {
        int w, h;
        pixSize(&w, &h);
        if (!AAT || AAW != w * 2 || AAH != h * 2) {
            if (AAT) SDL_DestroyTexture(AAT);
            AAT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w * 2, h * 2);
            AAW = w * 2;
            AAH = h * 2;
            if (AAT) {
                SDL_SetTextureScaleMode(AAT, SDL_ScaleModeLinear);
                SDL_SetTextureBlendMode(AAT, SDL_BLENDMODE_NONE);
            }
        }
        SDL_Texture *prevT = SDL_GetRenderTarget(ren); /* PageJaw 게임 칸에 그리는 중이면 그 판으로 되돌림 */
        if (AAT && SDL_SetRenderTarget(ren, AAT) == 0) {
            int r, g, b;
            hexRGB(bgNow, &r, &g, &b);
            SDL_SetRenderDrawColor(ren, (Uint8)r, (Uint8)g, (Uint8)b, 255);
            SDL_RenderClear(ren);
            SDL_RenderSetScale(ren, 2, 2);
            AAOV[0] = w;
            AAOV[1] = h;
            {
                double q0 = perf_now();
                render3dIn(dl);
                TT[5] += perf_now() - q0;
            }
            AAOV[0] = AAOV[1] = 0;
            SDL_RenderSetScale(ren, 1, 1);
            SDL_SetRenderTarget(ren, prevT);
            SDL_RenderCopy(ren, AAT, NULL, NULL);
            return;
        }
    }
#endif
    /* JDH_R3_STATS=1: 3D 그리기 평균 ms · 삼각형 (2 초마다) */
    static int st = -1;
    static double tS, t0;
    static long nTri, nTer, nOb, nObD, nBat;
    static double mS[3];
    static int nS;
    if (st < 0) st = getenv("JDH_R3_STATS") != NULL;
    if (FL_ON < 0) {
        const char *e = getenv("JDH_FRAMELOG");
        FL_ON = e && *e ? 1 : 0;
    }
    double a0 = st || FL_ON > 0 ? perf_now() : 0;
    envFrame();
    envCapture(dl);
    memset(FBR, 0, sizeof FBR);
    R3_FB = 0;
    R3_BK[0] = R3_BK[1] = R3_BK[2] = R3_BK[3] = 0;
    R3_TERT = R3_OBJ = R3_OBJD = R3_BAT = 0;
    R3_MS[0] = R3_MS[1] = R3_MS[2] = 0;
    for (int q = 0; q < 4; q++) {
        SPK[q] = 0;
        SPKN[q] = 0;
    }
    mirPass(dl);
    {
        double q0 = perf_now();
        render3dIn(dl);
        TT[5] += perf_now() - q0;
    }
    /* JDH_FRAMELOG=파일: 0.5 초마다 요약 + JDH_FRAMELOG_MS (기본 12) ms 넘은 프레임 한 줄씩 (+ 3D 부분 · 그리기 밖:
     * 입력 · 물리 · run · 잠금 (= 스크립트) · 잠) (실제 PC 의 끊김 원인 찾기) */
    if (FL_ON > 0) {
        static double lastS, w0, wMax, wSum, wCpu, wGl, wPr;
        static int wN;
        static FILE *ff;
        static long fc0[8];
        if (!ff) {
            ff = fopen(getenv("JDH_FRAMELOG"), "w");
            if (!ff) FL_ON = 0;
        }
        double e_ = perf_now(), fr = lastS ? a0 - lastS : 0, cpu = e_ - a0 - R3_MS[2];
        lastS = a0;
        if (!w0) w0 = a0;
        static double prevGl, prevCpu, prevPr;
        static long pc[8];
        /* 이보다 긴 프레임은 한 줄씩 (165 Hz 한 프레임 = 6 ms) */
        static double flMs = -1;
        if (flMs < 0) {
            const char *e = getenv("JDH_FRAMELOG_MS");
            flMs = e ? atof(e) : 12;
        }
        if (ff && fr > flMs)
            fprintf(
                ff,
                "  끊김 %.0f ms (지난 프레임: 3D CPU %.1f · GL/GPU %.1f · 화면 내기 %.1f · 나머지 %.1f · 텍스쳐 올림 %ld KB · 만들기 %ld · "
                "밉맵 %ld (%ld KB) · 붙박이 버퍼 %ld KB · 흘림 %ld KB · 굽기 %ld · 그림나무 %ld · 셰이더 %.0f ms %d 개)\n",
                fr, prevCpu, prevGl, prevPr, fr - prevCpu - prevGl - prevPr, pc[0] >> 10, pc[4], pc[1], pc[2] >> 10,
                pc[3] >> 10, pc[5] >> 10, pc[6], pc[7], SHMS, SHN);
        if (fr > flMs) SHMS = 0, SHN = 0;
        static double pv[16];
        double cv[16] = {R3_MS[0],  R3_MS[1],  SPK[0],    SPK[1],    SPK[2], SPK[3], RT_FLR[0], RT_FLR[1],
                         RT_FLR[2], RT_FLR[3], RT_FLR[4], RT_FLR[5], R3P[0], R3P[1], R3P[2],    R3P[3]};
        for (int q = 0; q < 6; q++) RT_FLR[q] = 0;
        double pin[4] = {RD_PIN[0], RD_PIN[1], RD_PIN[2], RD_PIN[3]};
        RD_PIN[0] = RD_PIN[1] = RD_PIN[2] = RD_PIN[3] = 0;
        static double ttP[6], ttD[6], ttPv[6];
        for (int q = 0; q < 6; q++) {
            ttD[q] = TT[q] - ttP[q];
            ttP[q] = TT[q];
        }
        if (ff && fr > flMs)
            fprintf(
                ff,
                "    └ 3D: 지형 %.1f · 정렬 %.1f · 굽기 %.1f · 풀 %.1f · 풀색 %.1f · 그림나무 %.1f · 준비 %.1f · 격자 %.1f · 물체 %.1f "
                "· 층 %.1f [지형 그림 %.1f · 지형 메쉬 %.1f · 풀 %.1f · 붙박이 목록 %.1f] │ 밖: 입력 %.1f (이벤트 %.0f · SDL 펌프 %.1f · 처리 "
                "최대 %.1f · 마우스 이동 %.0f) · 물리 %.1f · run 기다림 %.1f · 잠금 기다림 %.1f · 잠 %.1f (넘침 최대 %.1f) "
                "· 엔진 프레임 일 %.1f · 그리기 앞 %.1f · 2D %.1f (3D 위 표시 %.1f · 2D 물체 %.1f · UI %.1f) · 그리기 전체 %.1f\n",
                pv[0], pv[1], pv[2], pv[3], pv[4], pv[5], pv[12], pv[13], pv[14], pv[15], ttPv[2], ttPv[3], ttPv[4],
                ttPv[0], cv[6], pin[0], pin[1], pin[2], pin[3], cv[7], cv[8], cv[9], cv[10], cv[11], RT_FLR[6], GPF[0],
                GPF[1], GPS[0], GPS[1], GPS[2], RT_FLR[7]);
        memcpy(pv, cv, sizeof pv);
        memcpy(ttPv, ttD, sizeof ttPv);
        RT_FLR[6] = RT_FLR[7] = 0;
        wN++;
        wSum += fr;
        if (fr > wMax) wMax = fr;
        wCpu += cpu;
        wGl += R3_MS[2];
        wPr += FL_PRES;
        prevGl = R3_MS[2];
        prevCpu = cpu;
        prevPr = FL_PRES;
        FL_PRES = 0;
        for (int q = 0; q < 8; q++) {
            pc[q] = FLC[q] - fc0[q];
            fc0[q] = FLC[q];
        }
        if (ff && a0 - w0 >= 500) {
            fprintf(
                ff,
                "%.1f s · fps %.1f · 최악 %.0f ms · 평균 3D CPU %.1f · GL/GPU %.1f · 화면 내기 %.1f · 나머지 %.1f · 삼각형 %d · 붙박이 %d\n",
                a0 / 1000, wN * 1000.0 / (a0 - w0), wMax, wCpu / wN, wGl / wN, wPr / wN, (wSum - wCpu - wGl - wPr) / wN,
                nT3B, FL_RIT);
            fflush(ff);
            w0 = a0;
            wN = 0;
            wMax = wSum = wCpu = wGl = wPr = 0;
        }
    }
    /* 개발용: CPU 몫 (굽기·풀·풀색·그림) 이 n ms 넘는 프레임도 찍음 */
    static double spkMs = -1;
    if (spkMs < 0) {
        const char *e = getenv("JDH_SPKMS");
        spkMs = e ? atof(e) : 0;
    }
    if (st && (perf_now() - a0 > 150 || (spkMs > 0 && SPK[0] + SPK[1] + SPK[2] + SPK[3] > spkMs)))
        fprintf(stderr,
                "[spike] %.0f ms · 굽기 %.0f (%ld) · 풀 %.0f (%ld) · 풀색 %.0f (%ld) · 지형 %.0f 정렬 %.0f GL %.0f\n",
                perf_now() - a0, SPK[0], SPKN[0], SPK[1], SPKN[1], SPK[2], SPKN[2], R3_MS[0], R3_MS[1], R3_MS[2]);
    if (st) {
        tS += perf_now() - a0;
        nTri += nT3B;
        nTer += R3_TERT;
        nOb += R3_OBJ;
        nObD += R3_OBJD;
        nBat += R3_BAT;
        for (int q = 0; q < 3; q++) mS[q] += R3_MS[q];
        nS++;
        if (!t0) t0 = a0;
        if (a0 - t0 > 2000) {
            fprintf(
                stderr,
                "[r3] %.2f ms · tris %ld (지형 %ld) · 물체 %ld (건너뜀 %ld) · 묶음 %ld · 지형 %.1f 정렬 %.1f GL %.1f ms · %s\n",
                tS / nS, nTri / nS, nTer / nS, nOb / nS, nObD / nS, nBat / nS, mS[0] / nS, mS[1] / nS, mS[2] / nS,
                GLON ? "GL" : "SW");
            fprintf(
                stderr,
                "[ct] 고르기 %.1f · 그림 %.1f (%ld) · 모델 %.1f ms (%ld · 삼각형 %ld · 붙박이 %ld · 인스턴스 %ld · 칸째 그림 %ld)\n",
                CT_MS[0] / nS, CT_MS[1] / nS, CT_N[1] / nS, CT_MS[2] / nS, CT_N[2] / nS, CT_N[3] / nS, RT_NM / nS,
                R3_INST / nS, IMPC_N / nS);
            fprintf(stderr, "[lod] 한도 배율 %.2f · 꼭짓점 %.0f\n", LODK, LODCp);
#if defined(__GLIBC__) && !defined(JB_WASM)
#if __GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33)
            {
                struct mallinfo2 mi = mallinfo2();
                fprintf(stderr, "[mem] 힙 %.1f MB (큰 블록 %.1f MB)\n", (mi.uordblks + mi.hblkhd) / 1048576.0,
                        mi.hblkhd / 1048576.0);
            }
#else /* glibc 2.28 대상 (tools/linux/build.sh) 에는 mallinfo2 가 없음 */
            {
                struct mallinfo mi = mallinfo();
                fprintf(stderr, "[mem] 힙 %.1f MB (큰 블록 %.1f MB)\n",
                        ((double)(unsigned)mi.uordblks + (unsigned)mi.hblkhd) / 1048576.0,
                        (unsigned)mi.hblkhd / 1048576.0);
            }
#endif
#endif
            fprintf(
                stderr,
                "[bat] 인스턴스 %ld · 낱 모델 %ld · 풀 %ld · 지형 %ld (먼 묶음 %ld) 안보임 %ld 가까움 %ld 텍없음 %ld 지남 %ld 사본 %ld  해상 %ld 페이드 %ld\n",
                R3_BK[0], R3_BK[1], R3_BK[2], R3_BK[3], R3_FB, FBR[0], FBR[1], FBR[2], FBR[3], FBR[4], FBR[5], FBR[6]);
            RT_NM = 0;
            R3_INST = 0;
            memset(CT_MS, 0, sizeof CT_MS);
            memset(CT_N, 0, sizeof CT_N);
            IMPC_N = 0;
            tS = 0;
            nTri = nTer = nOb = nObD = nBat = 0;
            mS[0] = mS[1] = mS[2] = 0;
            nS = 0;
            t0 = a0;
        }
    }
}

/* jook 몸 테두리 (jook.setBoxVisible) — 상자 = 모서리 12 개 · 공 = 큰 원 3 개 · 트리거는 노랑 · 그 밖은 초록
 * (render3d 의 카메라 그대로) */
static int w3s(const double *p, float *x, float *y) {
    double d[3] = {p[0] - C3E[0], p[1] - C3E[1], p[2] - C3E[2]}, c[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)};
    if (c[2] < NEAR3) return 0;
    *x = (float)(C3W / 2 + C3f * c[0] / c[2]);
    *y = (float)(C3H / 2 - C3f * c[1] / c[2]);
    return 1;
}

/* 작은 SDL (wasm) 은 DrawLinesF 만 */
static void wline(const double *a, const double *b) {
    SDL_FPoint p[2];
    if (w3s(a, &p[0].x, &p[0].y) && w3s(b, &p[1].x, &p[1].y)) SDL_RenderDrawLinesF(ren, p, 2);
}

/* Emulator 편집 손잡이 — 옮기기 (화살표) · 크기 (끝 네모) · 돌리기 (고리) · X 빨강 · Y 초록 · Z 파랑 (화면 픽셀 ·
 * 그린 뒤 마우스가 이것으로 고름) */
static struct {
    int on, dim;
    float o[2], a[3][2], ring[3][33][2];
    int rok[3][33];
    double L, ax[3][3];
} GZ;

static const Uint8 GZC[3][3] = {{235, 77, 75}, {106, 186, 76}, {72, 126, 232}};

static void gzLine(float x0, float y0, float x1, float y1) { /* 굵기 3 픽셀 */
    float dx = x1 - x0, dy = y1 - y0, L = sqrtf(dx * dx + dy * dy);
    if (L < 1e-3f) return;
    for (int d = -1; d <= 1; d++) {
        float nx = -dy / L * d, ny = dx / L * d;
        SDL_FPoint p[2] = {{x0 + nx, y0 + ny}, {x1 + nx, y1 + ny}};
        SDL_RenderDrawLinesF(ren, p, 2);
    }
}

static void gzHead(float x0, float y0, float x1, float y1) {
    float dx = x1 - x0, dy = y1 - y0, L = sqrtf(dx * dx + dy * dy);
    if (L < 1e-3f) return;
    float ux = dx / L, uy = dy / L;
    if (EMU_TOOL == 0 || EMU_TOOL == 3) {
        SDL_FPoint p[4] = {{x1 + ux * 12, y1 + uy * 12},
                           {x1 - uy * 6, y1 + ux * 6},
                           {x1 + uy * 6, y1 - ux * 6},
                           {x1 + ux * 12, y1 + uy * 12}};
        SDL_RenderDrawLinesF(ren, p, 4);
        for (int t = 1; t < 6; t++) {
            SDL_FPoint q[2] = {{x1 - uy * t, y1 + ux * t}, {x1 + uy * t, y1 - ux * t}};
            q[0].x += ux * (6 - t) * 2;
            q[0].y += uy * (6 - t) * 2;
            q[1].x += ux * (6 - t) * 2;
            q[1].y += uy * (6 - t) * 2;
            SDL_RenderDrawLinesF(ren, q, 2);
        }
    } else
        for (int t = -5; t <= 5; t++) {
            SDL_FPoint q[2] = {{x1 - 5, y1 + t}, {x1 + 5, y1 + t}};
            SDL_RenderDrawLinesF(ren, q, 2);
        }
}

static void gzRingDraw(int k) {
    SDL_SetRenderDrawColor(ren, GZC[k][0], GZC[k][1], GZC[k][2], 255);
    for (int i = 0; i < 32; i++)
        if (GZ.rok[k][i] && GZ.rok[k][i + 1])
            gzLine(GZ.ring[k][i][0], GZ.ring[k][i][1], GZ.ring[k][i + 1][0], GZ.ring[k][i + 1][1]);
}

static void gzPivotMark(float cx, float cy) { /* 피벗 표시 = 노란 동그라미 + 십자 */
    SDL_SetRenderDrawColor(ren, 255, 214, 0, 255);
    SDL_FPoint p[25];
    for (int r = 9; r <= 10; r++) {
        for (int i = 0; i <= 24; i++) {
            double a = i * M_PI / 12;
            p[i].x = (float)(cx + r * cos(a));
            p[i].y = (float)(cy + r * sin(a));
        }
        SDL_RenderDrawLinesF(ren, p, 25);
    }
    SDL_FPoint h[2] = {{cx - 14, cy}, {cx + 14, cy}}, v[2] = {{cx, cy - 14}, {cx, cy + 14}};
    SDL_RenderDrawLinesF(ren, h, 2);
    SDL_RenderDrawLinesF(ren, v, 2);
}

static void gzDraw3(const double *c, const double *R, const double *rot, int grp) { /* 3D (render3d 의 카메라 그대로) */
    float cx, cy;
    if (!w3s(c, &cx, &cy)) return;
    double d[3] = {c[0] - C3E[0], c[1] - C3E[1], c[2] - C3E[2]}, z = dot3(d, C3F);
    if (z < NEAR3) return;
    double L = 90.0 * z / C3f;
    GZ.L = L;
    GZ.o[0] = cx;
    GZ.o[1] = cy;
    GZ.dim = 3;
    GZ.on = 1;
    double ry = rot[1] * D2R;
    for (int k = 0; k < 3; k++) {
        double *A = GZ.ax[k];
        /* 각도 = Ry · Rx · Rz: y 는 세계 Y · x 는 Y 로 돌린 X · z 는 제 Z */
        if (EMU_TOOL == 2) {
            if (k == 0) {
                A[0] = cos(ry);
                A[1] = 0;
                A[2] = -sin(ry);
            } else if (k == 1) {
                A[0] = 0;
                A[1] = 1;
                A[2] = 0;
            } else {
                A[0] = R[2];
                A[1] = R[5];
                A[2] = R[8];
            }
        } else if (EMU_TOOL == 1) {
            A[0] = R[k];
            A[1] = R[3 + k];
            A[2] = R[6 + k];
        } else {
            A[0] = k == 0;
            A[1] = k == 1;
            A[2] = k == 2;
        } /* 옮기기 · 피벗 = 세계 축 */
        if (EMU_TOOL == 2) {
            double u[3], v[3], t[3] = {fabs(A[0]) < .9, fabs(A[0]) >= .9, 0};
            cross3(A, t, u);
            norm3(u);
            cross3(A, u, v);
            for (int i = 0; i <= 32; i++) {
                double a = i * M_PI / 16, P[3];
                for (int q = 0; q < 3; q++) P[q] = c[q] + L * .8 * (cos(a) * u[q] + sin(a) * v[q]);
                GZ.rok[k][i] = w3s(P, &GZ.ring[k][i][0], &GZ.ring[k][i][1]);
            }
            gzRingDraw(k);
        } else {
            if (grp && EMU_TOOL == 1) {
                GZ.a[k][0] = cx;
                GZ.a[k][1] = cy;
                continue;
            } /* 묶음은 크기 없음 */
            double P[3] = {c[0] + A[0] * L, c[1] + A[1] * L, c[2] + A[2] * L};
            if (!w3s(P, &GZ.a[k][0], &GZ.a[k][1])) {
                GZ.a[k][0] = cx;
                GZ.a[k][1] = cy;
                continue;
            }
            SDL_SetRenderDrawColor(ren, GZC[k][0], GZC[k][1], GZC[k][2], 255);
            gzLine(cx, cy, GZ.a[k][0], GZ.a[k][1]);
            gzHead(cx, cy, GZ.a[k][0], GZ.a[k][1]);
        }
    }
    if (EMU_TOOL == 3) gzPivotMark(cx, cy);
}
#ifndef JB_WASM
/* 몸통 (상자) + 필름 통 둘 + 렌즈 (앞으로 벌어진 사각뿔) · 보는 곳까지 점선 */
static void camIcon(const double *eye, const double *at, double s, int main) {
    double f[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]}, L = sqrt(dot3(f, f));
    if (L < 1e-9) return;
    for (int q = 0; q < 3; q++) f[q] /= L;
    double up[3] = {0, 1, 0}, r[3], u[3];
    cross3(f, up, r);
    if (sqrt(dot3(r, r)) < 1e-6) {
        double z[3] = {0, 0, 1};
        cross3(f, z, r);
    }
    norm3(r);
    cross3(r, f, u);
    if (main) SDL_SetRenderDrawColor(ren, 120, 220, 255, 255);
    else SDL_SetRenderDrawColor(ren, 170, 180, 200, 255);
    double c[3], P[8][3];
    for (int q = 0; q < 3; q++) c[q] = eye[q] - f[q] * s * 0.55;
    for (int k = 0; k < 8; k++) {
        double a = k & 1 ? 0.32 : -0.32, b = k & 2 ? 0.26 : -0.26, d = k & 4 ? 0.5 : -0.5;
        for (int q = 0; q < 3; q++) P[k][q] = c[q] + (r[q] * a + u[q] * b + f[q] * d) * s;
    }
    for (int k = 0; k < 8; k++)
        for (int b = 1; b < 8; b <<= 1)
            if (!(k & b)) wline(P[k], P[k | b]);
    /* 필름 통 (원) */
    for (int w = 0; w < 2; w++) {
        double o[3], prev[3];
        for (int q = 0; q < 3; q++) o[q] = c[q] + u[q] * s * 0.5 + f[q] * s * (w ? 0.24 : -0.26);
        for (int i = 0; i <= 16; i++) {
            double t = i * M_PI / 8, p[3];
            for (int q = 0; q < 3; q++) p[q] = o[q] + (u[q] * cos(t) + f[q] * sin(t)) * s * 0.24;
            if (i) wline(prev, p);
            memcpy(prev, p, sizeof p);
        }
    }
    double E[4][3];
    for (int k = 0; k < 4; k++) {
        double a = k & 1 ? 0.3 : -0.3, b = k & 2 ? 0.24 : -0.24;
        for (int q = 0; q < 3; q++) E[k][q] = eye[q] + (f[q] * 0.45 + r[q] * a + u[q] * b) * s;
    }
    double B[3];
    for (int q = 0; q < 3; q++) B[q] = eye[q] - f[q] * s * 0.05;
    for (int k = 0; k < 4; k++) wline(B, E[k]);
    wline(E[0], E[1]);
    wline(E[1], E[3]);
    wline(E[3], E[2]);
    wline(E[2], E[0]);
    SDL_SetRenderDrawColor(ren, main ? 120 : 170, main ? 220 : 180, 255, 110);
    for (int i = 0; i < 24; i += 2) {
        double a[3], b[3];
        for (int q = 0; q < 3; q++) {
            a[q] = eye[q] + (at[q] - eye[q]) * i / 24.0;
            b[q] = eye[q] + (at[q] - eye[q]) * (i + 1) / 24.0;
        }
        wline(a, b);
    }
}

static void emuCamIcons(const Cam3 *game) {
    double ve[3] = {CAM3.eye[0], CAM3.eye[1], CAM3.eye[2]};
    static double E[16][3], A[16][3];
    int mi = -1, n = gfx_yun_cams(E, A, &mi, 16);
    if (!n) {
        memcpy(E[0], game->eye, sizeof E[0]);
        memcpy(A[0], game->at, sizeof A[0]);
        n = 1;
        mi = 0;
    } else if (mi >= 0) {
        memcpy(E[mi], game->eye, sizeof E[mi]);
        memcpy(A[mi], game->at, sizeof A[mi]);
    }
    for (int i = 0; i < n; i++) {
        double d[3] = {E[i][0] - ve[0], E[i][1] - ve[1], E[i][2] - ve[2]},
               s = fmin(3, fmax(0.25, sqrt(dot3(d, d)) * 0.06));
        camIcon(E[i], A[i], s, i == mi);
    }
    static double rp[80][3], kp[64][3];
    /* 카메라 키프레임: 눈이 지나는 길 (하늘색) · 키프레임 (마름모) */
    for (int a = 0;; a++) {
        int nk = 0, m = gfx_kef_cam_path(a, rp, 80, kp, 64, &nk);
        if (m < 0) break;
        SDL_SetRenderDrawColor(ren, 120, 220, 255, 255);
        for (int i = 1; i < m; i++) wline(rp[i - 1], rp[i]);
        for (int i = 0; i < nk; i++) {
            float x, y;
            if (!w3s(kp[i], &x, &y)) continue;
            for (int t = -6; t <= 6; t++) {
                float h = 6 - fabsf((float)t);
                SDL_FPoint q[2] = {{x - h, y + t}, {x + h, y + t}};
                SDL_RenderDrawLinesF(ren, q, 2);
            }
        }
    }
}
#endif
static void gzDraw2(float cx, float cy, double ppu, double ang) { /* 2D (화면 픽셀 · 위 = +y) */
    GZ.on = 1;
    GZ.dim = 2;
    GZ.o[0] = cx;
    GZ.o[1] = cy;
    GZ.L = 80 / (ppu > 1e-9 ? ppu : 1);
    double a = EMU_TOOL == 1 ? ang * D2R : 0;
    if (EMU_TOOL == 2) {
        GZ.ax[2][0] = 0;
        GZ.ax[2][1] = 0;
        GZ.ax[2][2] = -1; /* 보는 쪽 (2D 각도 + = 시계 반대) */
        for (int i = 0; i <= 32; i++) {
            double t = i * M_PI / 16;
            GZ.ring[2][i][0] = (float)(cx + 64 * cos(t));
            GZ.ring[2][i][1] = (float)(cy - 64 * sin(t));
            GZ.rok[2][i] = 1;
        }
        gzRingDraw(2);
        return;
    }
    for (int k = 0; k < 2; k++) {
        double ux = k == 0 ? cos(a) : -sin(a), uy = k == 0 ? sin(a) : cos(a);
        GZ.ax[k][0] = ux;
        GZ.ax[k][1] = uy;
        GZ.ax[k][2] = 0;
        GZ.a[k][0] = (float)(cx + ux * 80);
        GZ.a[k][1] = (float)(cy - uy * 80);
        SDL_SetRenderDrawColor(ren, GZC[k][0], GZC[k][1], GZC[k][2], 255);
        gzLine(cx, cy, GZ.a[k][0], GZ.a[k][1]);
        gzHead(cx, cy, GZ.a[k][0], GZ.a[k][1]);
    }
    if (EMU_TOOL == 3) gzPivotMark(cx, cy);
}

/* 발광 — 오브젝트 창에서 누른 것 (금색) · 오버레이로 고른 것 (주황) · 다중 선택 (하늘색): 화면에 비친 모양의 볼록
 * 껍질을 몇 겹으로 (벽 너머도 보임) */
static SDL_FPoint OVB[2];
static int OVBOK; /* 오버레이로 고른 것의 화면 상자 (픽셀) — 도구 단추를 그 옆에 */

static int hullF(SDL_FPoint *p, int n, SDL_FPoint *h) { /* 볼록 껍질 (monotone chain · p 는 정렬됨) */
    for (int i = 1; i < n; i++) {
        SDL_FPoint t = p[i];
        int j = i - 1;
        while (j >= 0 && (p[j].x > t.x || (p[j].x == t.x && p[j].y > t.y))) {
            p[j + 1] = p[j];
            j--;
        }
        p[j + 1] = t;
    }
    int k = 0;
    for (int i = 0; i < n; i++) {
        while (k >= 2 &&
               (h[k - 1].x - h[k - 2].x) * (p[i].y - h[k - 2].y) - (h[k - 1].y - h[k - 2].y) * (p[i].x - h[k - 2].x) <=
                   0)
            k--;
        h[k++] = p[i];
    }
    for (int i = n - 2, t = k + 1; i >= 0; i--) {
        while (k >= t &&
               (h[k - 1].x - h[k - 2].x) * (p[i].y - h[k - 2].y) - (h[k - 1].y - h[k - 2].y) * (p[i].x - h[k - 2].x) <=
                   0)
            k--;
        h[k++] = p[i];
    }
    return k > 1 ? k - 1 : k;
}

static void emuGlowDraw(SDL_FPoint *p, int n, int c) {
    static const Uint8 GC[3][3] = {{255, 209, 102}, {255, 159, 67}, {94, 200, 255}};
    static SDL_FPoint h[1100], q[1100];
    if (n < 2) return;
    if (n > 1024) n = 1024;
    int m = hullF(p, n, h);
    if (m < 2) return;
    float cx = 0, cy = 0;
    for (int i = 0; i < m; i++) {
        cx += h[i].x;
        cy += h[i].y;
    }
    cx /= m;
    cy /= m;
    if (c == 1)
        for (int i = 0; i < m; i++) {
            if (!OVBOK) {
                OVB[0] = OVB[1] = h[i];
                OVBOK = 1;
            }
            OVB[0].x = fminf(OVB[0].x, h[i].x);
            OVB[0].y = fminf(OVB[0].y, h[i].y);
            OVB[1].x = fmaxf(OVB[1].x, h[i].x);
            OVB[1].y = fmaxf(OVB[1].y, h[i].y);
        }
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    for (int pass = 6; pass >= 0; pass--) {
        float e = 1.5f + pass * 1.5f;
        SDL_SetRenderDrawColor(ren, GC[c][0], GC[c][1], GC[c][2], (Uint8)(pass == 0 ? 255 : 170 / (pass + 1)));
        for (int i = 0; i < m; i++) {
            float dx = h[i].x - cx, dy = h[i].y - cy, d = sqrtf(dx * dx + dy * dy);
            if (d < 1e-3f) d = 1e-3f;
            q[i].x = h[i].x + dx / d * e;
            q[i].y = h[i].y + dy / d * e;
        }
        q[m] = q[0];
        SDL_RenderDrawLinesF(ren, q, m + 1);
    }
}

static void glow3(void) { /* render3d 바로 뒤 (그 카메라 그대로) */
    Obj *v[256];
    int col[256], n = gfx_emu_glow(v, col, 256);
    static SDL_FPoint P[1100];
    for (int i = 0; i < n; i++) {
        Obj *o = v[i];
        if (o->kind != OK_M3D || !o->m3) continue;
        M3 *m = o->m3;
        int np = 0;
        XF3 xf = {{o->scale[0], o->scale[1], m->sz},
                  {o->pos[0], o->pos[1], m->z},
                  cos(m->rot[0] * D2R),
                  sin(m->rot[0] * D2R),
                  cos(m->rot[1] * D2R),
                  sin(m->rot[1] * D2R),
                  cos(m->rot[2] * D2R),
                  sin(m->rot[2] * D2R)};
        double W[3], Cm[3];
        if (m->model && m->model->nv) {
            int st = m->model->nv / 1000 + 1;
            for (int k = 0; k < m->model->nv && np < 1024; k += st) {
                xf3(&xf, m->model->v[k][0], m->model->v[k][1], m->model->v[k][2], W, Cm);
                if (w3s(W, &P[np].x, &P[np].y)) np++;
            }
        } else
            for (int k = 0; k < 8; k++) {
                xf3(&xf, k & 1 ? .5 : -.5, k & 2 ? .5 : -.5, k & 4 ? .5 : -.5, W, Cm);
                if (w3s(W, &P[np].x, &P[np].y)) np++;
            }
        emuGlowDraw(P, np, col[i]);
    }
}

/* 오버레이 도구 단추 (고른 것 옆 · 세로): 옮기기 · 크기 · 돌리기 · 피벗 (켜고 끔) · ModelList · 닫기 */
#define OVN 6

static void ovlRect(int i, float *x, float *y, float *s) {
    int pw, ph;
    pixSize(&pw, &ph);
    float k = (float)fmax(1, pw / 1280.0);
    *s = 28 * k;
    float bx = OVB[1].x + 12 * k, by = OVB[0].y;
    if (bx + *s > pw - 4) bx = OVB[0].x - 12 * k - *s;
    if (bx < 4) bx = 4;
    if (by + OVN * (*s + 3 * k) > ph - 4) by = ph - 4 - OVN * (*s + 3 * k);
    if (by < 4) by = 4;
    *x = bx;
    *y = by + i * (*s + 3 * k);
}

static void gtmIcon(int t, float x, float y, float s);

static void ovlDraw(void) {
    if (!EMU_OVL || !OVBOK) return;
    for (int i = 0; i < OVN; i++) {
        float x, y, s;
        ovlRect(i, &x, &y, &s);
        int on = i < 3 ? EMU_TOOL == i : i == 3 ? EMU_TOOL == 3 : 0;
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ren, on ? 74 : i == 5 ? 60 : 30, on ? 136 : 33, on ? 255 : 38, on ? 220 : 190);
        SDL_FRect b = {x, y, s, s};
        SDL_RenderFillRectF(ren, &b);
        SDL_SetRenderDrawColor(ren, 255, 159, 67, 200);
        {
            SDL_FPoint e[5] = {{x, y}, {x + s, y}, {x + s, y + s}, {x, y + s}, {x, y}};
            SDL_RenderDrawLinesF(ren, e, 5);
        }
        SDL_SetRenderDrawColor(ren, 255, 255, 255, 235);
        if (i < 4) gtmIcon(i, x, y, s);
        /* ◇ ModelList */
        else if (i == 4) {
            float cx = x + s / 2, cy = y + s / 2, r = s * .28f;
            SDL_FPoint d[5] = {{cx, cy - r}, {cx + r, cy}, {cx, cy + r}, {cx - r, cy}, {cx, cy - r}};
            SDL_RenderDrawLinesF(ren, d, 5);
            SDL_FRect c = {cx - 2, cy - 2, 4, 4};
            SDL_RenderFillRectF(ren, &c);
        } else {
            float r = s * .25f, cx = x + s / 2, cy = y + s / 2;
            gzLine(cx - r, cy - r, cx + r, cy + r);
            gzLine(cx - r, cy + r, cx + r, cy - r);
        }
    }
}

static int ovlHit(double px, double py) {
    if (!EMU_OVL || !OVBOK) return -1;
    for (int i = 0; i < OVN; i++) {
        float x, y, s;
        ovlRect(i, &x, &y, &s);
        if (px >= x && px < x + s && py >= y && py < y + s) return i;
    }
    return -1;
}

/* 편집 도구 메뉴 — 창 오른쪽 위 작은 단추 넷 (옮기기 · 크기 · 돌리기 · 피벗) · 누르면 도구가 바뀜 (W · R · E · T 와 같음) */
static const int GTM_ORD[4] = {0, 1, 2, 3};

static void gtmRect(int i, float *x, float *y, float *s) {
    int pw, ph;
    pixSize(&pw, &ph);
    float k = (float)fmax(1, unitPx() > 0 ? pw / 1280.0 : 1);
    *s = 30 * k;
    *x = pw - (4 - i) * (*s + 4 * k) - 6 * k;
    *y = 8 * k;
}

static void gtmIcon(int t, float x, float y, float s) {
    float cx = x + s / 2, cy = y + s / 2, r = s * .3f;
    if (t == 0) {
        gzLine(cx - r, cy, cx + r, cy);
        gzLine(cx, cy - r, cx, cy + r);
        for (int d = 0; d < 4; d++) {
            float ux = d == 0 ? 1 : d == 1 ? -1 : 0, uy = d == 2 ? 1 : d == 3 ? -1 : 0;
            SDL_FPoint p[3] = {{cx + ux * r - uy * 4 - ux * 4, cy + uy * r + ux * 4 - uy * 4},
                               {cx + ux * (r + 1), cy + uy * (r + 1)},
                               {cx + ux * r + uy * 4 - ux * 4, cy + uy * r - ux * 4 - uy * 4}};
            SDL_RenderDrawLinesF(ren, p, 3);
        }
    } else if (t == 1) {
        SDL_FPoint b[5] = {{cx - r, cy - r * .2f},
                           {cx + r * .2f, cy - r * .2f},
                           {cx + r * .2f, cy + r},
                           {cx - r, cy + r},
                           {cx - r, cy - r * .2f}};
        SDL_RenderDrawLinesF(ren, b, 5);
        gzLine(cx, cy, cx + r, cy - r);
        SDL_FPoint h[3] = {{cx + r - 6, cy - r}, {cx + r, cy - r}, {cx + r, cy - r + 6}};
        SDL_RenderDrawLinesF(ren, h, 3);
    } else if (t == 2) {
        SDL_FPoint p[22];
        for (int i = 0; i < 22; i++) {
            double a = (40 + i * 13) * M_PI / 180;
            p[i].x = (float)(cx + r * cos(a));
            p[i].y = (float)(cy - r * sin(a));
        }
        SDL_RenderDrawLinesF(ren, p, 22);
        for (int i = 20; i < 22; i++) {
        }
        SDL_FPoint h[3] = {{p[21].x - 5, p[21].y - 3}, {p[21].x, p[21].y}, {p[21].x + 1, p[21].y - 6}};
        SDL_RenderDrawLinesF(ren, h, 3);
    } else {
        gzPivotMark(cx, cy);
    }
}

static void gtmDraw(void) {
    for (int i = 0; i < 4; i++) {
        float x, y, s;
        gtmRect(i, &x, &y, &s);
        int on = EMU_TOOL == GTM_ORD[i];
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ren, on ? 74 : 30, on ? 136 : 33, on ? 255 : 38, on ? 210 : 170);
        SDL_FRect b = {x, y, s, s};
        SDL_RenderFillRectF(ren, &b);
        SDL_SetRenderDrawColor(ren, 255, 255, 255, on ? 255 : 200);
        gtmIcon(GTM_ORD[i], x, y, s);
    }
}

static int gtmHit(double px, double py) {
    for (int i = 0; i < 4; i++) {
        float x, y, s;
        gtmRect(i, &x, &y, &s);
        if (px >= x && px < x + s && py >= y && py < y + s) return GTM_ORD[i];
    }
    return -1;
}

static void boxWire(DrawList *dl) {
    for (int i = 0; i < dl->n; i++) {
        /* 묶음 (body 3) 은 부분만 그림 */
        Obj *o = dl->v[i];
        if (o->kind != OK_M3D || !o->m3 || !o->m3->body || o->m3->body == 3) continue;
        M3 *m = o->m3;
        double c[3] = {o->pos[0] + m->boff[0], o->pos[1] + m->boff[1], m->z + m->boff[2]};
        if (m->btrig) SDL_SetRenderDrawColor(ren, 255, 214, 0, 255);
        else SDL_SetRenderDrawColor(ren, 77, 226, 120, 255);
        if (m->body == 4) { /* 폴리곤 몸: 껍질 모서리 · 공 · 삼각형 (3000 개까지) */
            JPoly *P = m->poly;
            if (!P || P->key[9] != 1) continue;
            for (int k = 0; k < P->nh; k++) {
                JHull *H = &P->h[k];
                for (int e = 0; e < H->ne; e++) wline(H->v[H->e[e][0]], H->v[H->e[e][1]]);
            }
            for (int k = 0; k < P->ns; k++)
                for (int ax = 0; ax < 3; ax++)
                    for (int q = 0; q < 24; q++) {
                        double a0 = q * 2 * M_PI / 24, a1 = (q + 1) * 2 * M_PI / 24, p0[3], p1[3];
                        int u = (ax + 1) % 3, v = (ax + 2) % 3;
                        for (int z = 0; z < 3; z++) {
                            p0[z] = P->s[k][z];
                            p1[z] = P->s[k][z];
                        }
                        p0[u] += P->s[k][3] * cos(a0);
                        p0[v] += P->s[k][3] * sin(a0);
                        p1[u] += P->s[k][3] * cos(a1);
                        p1[v] += P->s[k][3] * sin(a1);
                        wline(p0, p1);
                    }
            for (int k = 0; k < P->nt && k < 3000; k++) {
                wline(P->t[k], P->t[k] + 3);
                wline(P->t[k] + 3, P->t[k] + 6);
                wline(P->t[k] + 6, P->t[k]);
            }
            continue;
        }
        if (m->body == 1) {
            double h[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2}, P[8][3];
            for (int k = 0; k < 8; k++) {
                P[k][0] = c[0] + (k & 1 ? h[0] : -h[0]);
                P[k][1] = c[1] + (k & 2 ? h[1] : -h[1]);
                P[k][2] = c[2] + (k & 4 ? h[2] : -h[2]);
            }
            for (int k = 0; k < 8; k++)
                for (int b = 1; b < 8; b <<= 1)
                    if (!(k & b)) wline(P[k], P[k | b]);
        } else {
            for (int ax = 0; ax < 3; ax++)
                for (int k = 0; k < 32; k++) {
                    double a0 = k * 2 * M_PI / 32, a1 = (k + 1) * 2 * M_PI / 32, p0[3], p1[3];
                    for (int q = 0; q < 3; q++) {
                        p0[q] = c[q];
                        p1[q] = c[q];
                    }
                    int u = (ax + 1) % 3, v = (ax + 2) % 3;
                    p0[u] += m->brad * cos(a0);
                    p0[v] += m->brad * sin(a0);
                    p1[u] += m->brad * cos(a1);
                    p1[v] += m->brad * sin(a1);
                    wline(p0, p1);
                }
        }
    }
}
