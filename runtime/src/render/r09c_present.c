/* r09c_present.c — 한 프레임 내보내기 · 화면 찍기
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

void rd_paint(void) {
#ifndef JB_WASM
    if (FS_PEND && win) {
        FS_PEND = 0;
        SDL_SetWindowFullscreen(win, RT_OPT.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    }
#endif
    if (!opened || !ren) return;
#ifndef JB_WASM
    if (pg_on()) {
        pagePaint();
        return;
    }
#endif
#ifndef JB_WASM
    { /* 개발용 JDH_CPULOG=파일: 프레임마다 "시각 · 그리기 전체 ms · 그중 GL ms · 3D 시작까지 ms" (끊기는 프레임 찾기) */
        static int on = -1;
        static FILE *cf;
        if (on < 0) {
            const char *e = getenv("JDH_CPULOG");
            on = e && *e && (cf = fopen(e, "w")) ? 1 : 0;
        }
        if (on) {
            double t0 = perf_now();
            R3_MS[2] = 0;
            memset(TT, 0, sizeof TT);
            gamePaint();
            fprintf(cf, "%.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f\n", t0, perf_now() - t0,
                    R3_MS[2], R3_MS[0], R3_MS[1], SPK[1], SPK[2], SPK[3], TT[0], TT[1], TT[2], TT[3], TT[4], TT[5]);
            return;
        }
    }
#endif
    { /* Emulator 장면 보기: 그림만 고른 장면으로 · 지금 켜진 장면이 아니면 왼쪽 위에 「장면 멈춤」 */
        extern int gfx_view_begin(void);
        extern void gfx_view_end(int);
        extern const char *gfx_view_frozen(void);
        const char *fz = gfx_view_frozen();
        int vk = gfx_view_begin();
        if (vk < 0) pipPass(); /* 장면 칸들을 먼저 판에 (Emulator 장면 보기 중에는 그대로) */
        gamePaint();
        gfx_view_end(vk);
#ifndef JB_WASM
        if (fz) {
            static TextImg ti;
            char *t = jb_fmt("■ 장면 멈춤 — %s", fz);
            textImgMake(&ti, t, 18, "#ffffff", 0, 1, 1);
            free(t);
            if (ti.tex) {
                int pw, ph;
                pixSize(&pw, &ph);
                (void)ph;
                float k = (float)fmax(1, pw / 1280.0), x = 8 * k, y = 8 * k;
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(ren, 40, 90, 170, 215);
                SDL_FRect b = {x, y, (float)ti.W + 16 * k, (float)ti.H + 8 * k};
                SDL_RenderFillRectF(ren, &b);
                SDL_FRect d = {x + 8 * k, y + 4 * k, (float)ti.W, (float)ti.H};
                SDL_SetTextureAlphaMod(ti.tex, 255);
                SDL_RenderCopyF(ren, ti.tex, NULL, &d);
            }
        }
#endif
    }
}

void rd_present(void) {
    if (opened && ren) {
        double t = FL_ON > 0 ? perf_now() : 0;
        SDL_RenderPresent(ren);
#if defined(_WIN32) && !defined(JB_WASM)
        /* JDH_DWMFLUSH=1: 창 모드에서 GL vsync 대신 Windows 화면 합성기 (DWM) 박자에 맞춤 — GL vsync 와 DWM 합성이 따로
     * 놀아 가끔 한 번 더 기다리는 것 시험용 */
        {
            static int dm = -1;
            static HRESULT(WINAPI * dwmFlush)(void);
            if (dm < 0) {
                dm = getenv("JDH_DWMFLUSH") != NULL;
                if (dm) {
                    HMODULE h = LoadLibraryA("dwmapi.dll");
                    dwmFlush = h ? (HRESULT(WINAPI *)(void))GetProcAddress(h, "DwmFlush") : NULL;
                    if (!dwmFlush) dm = 0;
                    else SDL_RenderSetVSync(ren, 0);
                }
            }
            if (dm && !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN)) dwmFlush();
        }
#endif
        if (FL_ON > 0) FL_PRES += perf_now() - t;
    }
}

unsigned char *rd_read_pixels(int *pw, int *ph) {
    if (!opened || !ren) return NULL;
    int w, h;
    SDL_GetRendererOutputSize(ren, &w, &h);
    if (w <= 0 || h <= 0) return NULL;
    unsigned char *px = jb_alloc((size_t)w * h * 4);
    if (SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ABGR8888, px, w * 4)) {
        free(px);
        return NULL;
    }
    *pw = w;
    *ph = h;
    return px;
}

int rd_shot(const char *png) {
    if (!opened || !ren) return 0;
    int w, h;
    SDL_GetRendererOutputSize(ren, &w, &h); /* 창 전체 (PageJaw 게임 칸이 있어도) */
    unsigned char *px = jb_alloc((size_t)w * h * 4);
    if (SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ABGR8888, px, w * 4)) {
        free(px);
        return 0;
    }
    /* .bmp = BMP (Emulator 플러그인이 LoadImage 로 읽음) */
    size_t L = strlen(png);
    int bmp = L > 4 && (!strcmp(png + L - 4, ".bmp") || !strcmp(png + L - 4, ".BMP"));
    if (bmp) { /* 24비트 (stb 의 32비트 BMP 는 V4 머리라 Windows LoadImage 가 못 읽음) */
        for (int i = 0, n = w * h; i < n; i++) {
            px[i * 3] = px[i * 4];
            px[i * 3 + 1] = px[i * 4 + 1];
            px[i * 3 + 2] = px[i * 4 + 2];
        }
        int ok = stbi_write_bmp(png, w, h, 3, px);
        free(px);
        return ok;
    }
    int ok = stbi_write_png(png, w, h, 4, px, w * 4);
    free(px);
    return ok;
}

void rd_quit(void) {
    if (sdlInit) SDL_Quit();
}

/* 오류: 창이 있거나 묶은 게임(EXE)이면 메시지 상자로도 보여 줌 */
void rt_show_error(const char *file, int line, const char *msg) {
    if (!RT_OPT.box && !win) return;
    char *t = file && *file ? jb_fmt("%s:%d\n%s", file, line, msg) : jb_strdup(msg);
#ifdef JB_CONSOLE
    jbp_error(P.name && *P.name ? P.name : "Jawbreaker", t);
    return;
#endif
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, P.name && *P.name ? P.name : "Jawbreaker", t, win);
}

/* ---------- 타일맵 (.tl JSON) ---------- */
/* t: 0 null 1 num 2 str 3 arr 4 obj 5 bool */
typedef struct J {
    int t;
    double n;
    char *s;
    struct J **a;
    char **k;
    int na;
} J;

static const char *jp;

static void jws(void) {
    while (*jp == ' ' || *jp == '\t' || *jp == '\n' || *jp == '\r') jp++;
}

static J *jv(void);

static char *jstr(void) {
    if (*jp != '"') return NULL;
    jp++;
    size_t cap = 64, n = 0;
    char *s = jb_alloc(cap);
    while (*jp && *jp != '"') {
        if (n + 8 > cap) {
            cap *= 2;
            s = jb_realloc(s, cap);
        }
        if (*jp == '\\') {
            jp++;
            if (!*jp) break;
            char e = *jp++;
            if (e == 'n') s[n++] = '\n';
            else if (e == 't') s[n++] = '\t';
            else if (e == 'u') {
                for (int k = 0; k < 4 && *jp && *jp != '"'; k++) jp++;
                s[n++] = '?';
            } else s[n++] = e;
        } else s[n++] = *jp++;
    }
    if (*jp == '"') jp++;
    s[n] = 0;
    return s;
}

static int jdeep; /* 겹친 깊이 — 깨진 파일의 [[[[… 이 스택을 넘기지 않게 */
static J *jv1(void);

static J *jv(void) {
    if (jdeep >= 200) return NULL;
    jdeep++;
    J *j = jv1();
    jdeep--;
    return j;
}

static J *jv1(void) {
    jws();
    J *j = jb_calloc(sizeof(J));
    if (*jp == '{') {
        jp++;
        j->t = 4;
        jws();
        if (*jp == '}') {
            jp++;
            return j;
        }
        for (;;) {
            jws();
            char *k = jstr();
            if (!k) return NULL;
            jws();
            if (*jp != ':') return NULL;
            jp++;
            J *v = jv();
            if (!v) return NULL;
            j->a = jb_realloc(j->a, sizeof(J *) * (j->na + 1));
            j->k = jb_realloc(j->k, sizeof(char *) * (j->na + 1));
            j->a[j->na] = v;
            j->k[j->na] = k;
            j->na++;
            jws();
            if (*jp == ',') {
                jp++;
                continue;
            }
            if (*jp == '}') {
                jp++;
                break;
            }
            return NULL;
        }
        return j;
    }
    if (*jp == '[') {
        jp++;
        j->t = 3;
        jws();
        if (*jp == ']') {
            jp++;
            return j;
        }
        int cap = 0;
        for (;;) {
            J *v = NULL;
            const char *q = jp;
            while (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
            int neg = *q == '-', num = 0, nd = 0;
            const char *d = q + neg;
            while (*d >= '0' && *d <= '9' && nd < 5) {
                num = num * 10 + *d++ - '0';
                nd++;
            }
            /* 타일 번호 (-1 ~ 1023) 는 같은 값을 나눠 씀 — 칸마다 하나씩 만들면 큰 맵이 수백 MB */
            if (nd && nd < 5 && num < 1024 && !(neg && num != 1) && (*d == ',' || *d == ']')) {
                static J small[1025];
                v = &small[neg ? 0 : num + 1];
                v->t = 1;
                v->n = neg ? -1 : num;
                jp = d;
            } else v = jv();
            if (!v) return NULL;
            if (j->na == cap) {
                cap = cap ? cap * 2 : 4;
                j->a = jb_realloc(j->a, sizeof(J *) * cap);
            }
            j->a[j->na++] = v;
            jws();
            if (*jp == ',') {
                jp++;
                continue;
            }
            if (*jp == ']') {
                jp++;
                break;
            }
            return NULL;
        }
        return j;
    }
    if (*jp == '"') {
        j->t = 2;
        j->s = jstr();
        return j->s ? j : NULL;
    }
    if (!strncmp(jp, "true", 4)) {
        jp += 4;
        j->t = 5;
        j->n = 1;
        return j;
    }
    if (!strncmp(jp, "false", 5)) {
        jp += 5;
        j->t = 5;
        j->n = 0;
        return j;
    }
    if (!strncmp(jp, "null", 4)) {
        jp += 4;
        j->t = 0;
        return j;
    }
    char *e;
    j->n = strtod(jp, &e);
    if (e == jp) return NULL;
    jp = e;
    j->t = 1;
    return j;
}
