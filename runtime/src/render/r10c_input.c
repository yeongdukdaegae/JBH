/* r10c_input.c — 키 · 마우스 · 터치 · 창 이벤트
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void plog(int b, int id, char k, double x, double y) {
    if (nPtr[b] == 256) {
        memmove(ptrLog[b], ptrLog[b] + 1, sizeof(PtrEv) * 255);
        nPtr[b]--;
    }
    PtrEv *e = &ptrLog[b][nPtr[b]++];
    e->s = ++pSeq;
    e->id = id;
    e->k = k;
    e->x = x;
    e->y = y;
    e->t = perf_now();
}

static void keyNames(SDL_Keysym ks, char out[4][24], int *n) {
    *n = 0;
    const char *nm = NULL;
    char b[32];
    SDL_Keycode k = ks.sym;
    if (k >= 'a' && k <= 'z') {
        b[0] = (char)k;
        b[1] = 0;
        nm = b;
    } else if (k >= '0' && k <= '9') {
        b[0] = (char)k;
        b[1] = 0;
        nm = b;
    } else switch (k) {
            case SDLK_SPACE: nm = "space"; break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER: nm = "enter"; break;
            case SDLK_ESCAPE: nm = "esc"; break;
            case SDLK_UP: nm = "up"; break;
            case SDLK_DOWN: nm = "down"; break;
            case SDLK_LEFT: nm = "left"; break;
            case SDLK_RIGHT: nm = "right"; break;
            case SDLK_LSHIFT:
            case SDLK_RSHIFT: nm = "shift"; break;
            case SDLK_LCTRL:
            case SDLK_RCTRL: nm = "ctrl"; break;
            case SDLK_LALT:
            case SDLK_RALT: nm = "alt"; break;
            case SDLK_LGUI:
            case SDLK_RGUI: nm = "meta"; break;
            case SDLK_TAB: nm = "tab"; break;
            case SDLK_BACKSPACE: nm = "backspace"; break;
            case SDLK_DELETE: nm = "delete"; break;
            case SDLK_HOME: nm = "home"; break;
            case SDLK_END: nm = "end"; break;
            case SDLK_PAGEUP: nm = "pageup"; break;
            case SDLK_PAGEDOWN: nm = "pagedown"; break;
            case SDLK_INSERT: nm = "insert"; break;
            case SDLK_CAPSLOCK: nm = "capslock"; break;
            default:
                if (k >= SDLK_F1 && k <= SDLK_F12) {
                    snprintf(b, sizeof b, "f%d", (int)(k - SDLK_F1 + 1));
                    nm = b;
                } else if (k > 32 && k < 127) {
                    b[0] = (char)k;
                    b[1] = 0;
                    nm = b;
                }
        }
    if (nm) snprintf(out[(*n)++], 24, "%s", nm);
#ifdef __APPLE__
    /* 맥: Command 도 ctrl (Control 과 둘 다) */
    if (k == SDLK_LGUI || k == SDLK_RGUI) {
        snprintf(out[(*n)++], 24, "ctrl");
        snprintf(out[(*n)++], 24, "cmd");
    }
#endif
    /* e.code 쪽 이름 (Comma → "comma" 등) */
    static const struct {
        SDL_Keycode k;
        const char *n;
    } CODE[] = {{',', "comma"},  {'.', "period"},      {'/', "slash"},        {';', "semicolon"},
                {'\'', "quote"}, {'[', "bracketleft"}, {']', "bracketright"}, {'\\', "backslash"},
                {'-', "minus"},  {'=', "equal"},       {'`', "backquote"},    {0, NULL}};

    for (int i = 0; CODE[i].n; i++)
        if (CODE[i].k == k && *n < 4) snprintf(out[(*n)++], 24, "%s", CODE[i].n);
}

/* 입력칸을 고른 동안 게임에 0 으로 보이는 키 (글자 · 지우기 · 화살표 · Enter · Tab · Esc) */
static int inbTypeKey(const char *k) {
    if (!k[0] || !k[1] || ((unsigned char)k[0] >= 0x80)) return 1;
    static const char *const T[] = {"space",        "backspace", "delete", "enter",     "tab",       "escape",
                                    "left",         "right",     "up",     "down",      "home",      "end",
                                    "comma",        "period",    "slash",  "semicolon", "quote",     "bracketleft",
                                    "bracketright", "backslash", "minus",  "equal",     "backquote", NULL};
    for (int i = 0; T[i]; i++)
        if (!strcmp(T[i], k)) return 1;
    return 0;
}

int in_key(const char *canon) {
    if (!opened) return 0;
    if (gfx_inb_focus() && inbTypeKey(canon)) return 0;
    for (int i = 0; i < nHeld; i++)
        for (int q = 0; q < held[i].n; q++)
            if (!strcmp(held[i].names[q], canon)) return 1;
    for (int i = 0; i < nTaps; i++)
        if (!strcmp(taps[i].name, canon) && RT_FRAME <= taps[i].f + 1) return 1;
    return 0;
}

/* 장면 칸 (can.setPIPScene): 칸 장면의 명령 · 틱이 도는 동안 입력을 칸 안 좌표로 (칸 안에서 누른 것만 그 장면의 누름) */
static struct {
    int on;
    double u0, w0, h0, rx, ry, rw, rh, u1, w1, h1;
} IMAP;

static double pSX[2], pSY[2];

static void imPx(double x, double y, double *X, double *Y) {
    *X = x * IMAP.u0 + IMAP.w0 / 2;
    *Y = IMAP.h0 / 2 - y * IMAP.u0;
}

static int imIn(double x, double y) {
    if (!IMAP.on) return 1;
    double X, Y;
    imPx(x, y, &X, &Y);
    return X >= IMAP.rx && X < IMAP.rx + IMAP.rw && Y >= IMAP.ry && Y < IMAP.ry + IMAP.rh;
}

static void imU(double *x, double *y) {
    if (!IMAP.on) return;
    double X, Y;
    imPx(*x, *y, &X, &Y);
    X = (X - IMAP.rx) * IMAP.w1 / IMAP.rw;
    Y = (Y - IMAP.ry) * IMAP.h1 / IMAP.rh;
    *x = (X - IMAP.w1 / 2) / IMAP.u1;
    *y = (IMAP.h1 / 2 - Y) / IMAP.u1;
}

void rd_pip_ctx(int on, const float *r, int w,
                int h) { /* r = 칸의 화면 자리 (그리기 픽셀 x y w h) · w h = 칸 판 크기 */
    if (!on) {
        IMAP.on = 0;
        PIPV.on = 0;
        return;
    }
    int pw, ph;
    PIPV.on = 0;
    pixSize(&pw, &ph);
    IMAP.u0 = unitPx();
    IMAP.w0 = pw;
    IMAP.h0 = ph;
    IMAP.rx = r[0];
    IMAP.ry = r[1];
    IMAP.rw = r[2] > 1 ? r[2] : 1;
    IMAP.rh = r[3] > 1 ? r[3] : 1;
    PIPV.on = 1;
    PIPV.w = w > 1 ? w : 1;
    PIPV.h = h > 1 ? h : 1;
    IMAP.u1 = unitPx();
    IMAP.w1 = PIPV.w;
    IMAP.h1 = PIPV.h;
    IMAP.on = 1;
}

/* b: 0 = 왼쪽 · 터치 · 펜 · 1 = 오른쪽 */
int in_clicked(int b) {
    return opened && (pDown[b] > 0 || RT_FRAME <= tapF[b] + 1) && imIn(pSX[b], pSY[b]) ? 1 : 0;
}

int in_mouse_in(void) { return opened && mIn; }

void in_mouse(double *x, double *y) {
    *x = mx;
    *y = my;
    imU(x, y);
}

int in_clicks(int b, Click **out) {
    if (!IMAP.on) {
        *out = clickLog[b];
        return opened ? nClick[b] : 0;
    }
    static Click M[64];
    int n = 0;
    for (int i = 0; i < nClick[b] && n < 64; i++) {
        if (!imIn(clickLog[b][i].dx, clickLog[b][i].dy)) continue;
        M[n] = clickLog[b][i];
        imU(&M[n].dx, &M[n].dy);
        imU(&M[n].ux, &M[n].uy);
        n++;
    }
    *out = M;
    return opened ? n : 0;
}

int in_ptrlog(int b, PtrEv **out) {
    if (!IMAP.on) {
        *out = ptrLog[b];
        return opened ? nPtr[b] : 0;
    }
    static PtrEv M[256];
    int n = nPtr[b] < 256 ? nPtr[b] : 256;
    for (int i = 0; i < n; i++) {
        M[i] = ptrLog[b][i];
        imU(&M[i].x, &M[i].y);
    }
    *out = M;
    return opened ? n : 0;
}

int in_pointers(int b, double (**xy)[3]) {
    if (!IMAP.on) {
        *xy = ptrs[b];
        return opened ? nPtrs[b] : 0;
    }
    static double M[16][3];
    for (int i = 0; i < nPtrs[b]; i++) {
        M[i][0] = ptrs[b][i][0];
        M[i][1] = ptrs[b][i][1];
        M[i][2] = ptrs[b][i][2];
        imU(&M[i][1], &M[i][2]);
    }
    *xy = M;
    return opened ? nPtrs[b] : 0;
}

double in_wheel(void) { return wheelSum; }

/* can.lockMouse — 커서를 숨기고 창에 잡아 둠 (1인칭 시점) · 움직인 양은 can.MoveX · MoveY
 *   풀림: Esc · 다른 창으로 감 · 일시 정지 · Emulator 편집 → 화면을 누르면 다시 잡힘 (그 누름은 게임에 넘기지 않음) ·
 *     휴대폰은 마지막에 닿은 손가락이 움직인 양 */
static struct {
    int want, on, inj;
    volatile int req;
    double ax, ay, x, y;
    long f;
    int fid;
    double fx, fy;
} LKM;
#ifdef JB_WASM
extern __attribute__((import_module("jbwg"), import_name("mouse_lock"))) void jbwg_mouse_lock(int on);
extern __attribute__((import_module("jbwg"), import_name("mouse_locked"))) int jbwg_mouse_locked(void);

static void lkmSet(int on) { jbwg_mouse_lock(on); } /* 브라우저는 화면을 눌러야 잡히므로 wasm/jbw/ 가 다음 누름에 잡음 */

static int lkmOn(void) { return jbwg_mouse_locked(); }
#else
static void lkmSet(int on) {
    if (on == LKM.on) return;
    /* Emulator 탭에 끼운 창은 커서를 가운데로 되돌리는 방식 */
    if (on) SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_MODE_WARP, emu_embedded() || getenv("JDH_MOUSEWARP") ? "1" : "0");
    if (SDL_SetRelativeMouseMode(on ? SDL_TRUE : SDL_FALSE) && on) return;
    LKM.on = on;
    LKM.ax = LKM.ay = 0;
    if (on) EMU(emu_key("look@0;0", 1));
}

static int lkmOn(void) { return LKM.on; }
#endif
int rd_locked(void) {
    return LKM.want && (lkmOn() || LKM.inj);
} /* inj = 매크로 · 다시 넣기가 움직인 것도 잡힌 것으로 침 */

void rd_lock_mouse(int on) {
    LKM.want = on;
    LKM.ax = LKM.ay = LKM.x = LKM.y = 0;
    LKM.f = -1;
    LKM.inj = 0;
#ifdef JB_WASM
    lkmSet(on);
#else
    LKM.req = 1; /* 창을 가진 스레드 (rd_poll) 에서 */
#endif
    if (on) {
        mx = my = 0;
    }
}

static void lkmMove(double dx, double dy) {
    LKM.ax += dx;
    LKM.ay += dy;
}

/* 지난번에 읽은 프레임부터 움직인 양 (화면 단위 · 위 = +) — 같은 프레임 안에서는 몇 번 읽어도 같음 */
double in_move(int k) {
    if (LKM.f != RT_FRAME) {
        LKM.f = RT_FRAME;
        LKM.x = LKM.ax;
        LKM.y = LKM.ay;
        LKM.ax = LKM.ay = 0;
    }
    return k ? LKM.y : LKM.x;
}
#ifdef JB_WASM
__attribute__((export_name("jbw_ev_look"))) void jbw_ev_look(double dx, double dy) {
    double x0, y0, x1, y1;
    toUnits(0, 0, &x0, &y0);
    toUnits(1000, 1000, &x1, &y1);
    lkmMove(dx * (x1 - x0) / 1000, dy * (y1 - y0) / 1000);
}
#endif
int in_touch(int i, double *x, double *y) {
    if (!opened) return 0;
    if (i < 0) return nFing;
    if (i >= nFing) return 0;
    *x = fing[i][1];
    *y = fing[i][2];
    imU(x, y);
    return 1;
}

static void fingSet(int id, double x, double y, int kind) { /* kind 0 움직임 · 1 닿음 · 2 뗌 */
    int fi = -1;
    for (int i = 0; i < nFing; i++)
        if ((int)fing[i][0] == id) fi = i;
    if (kind == 2) {
        if (fi >= 0) {
            memmove(fing[fi], fing[fi + 1], sizeof fing[0] * (nFing - fi - 1));
            nFing--;
        }
        return;
    }
    if (fi < 0) {
        if (kind == 0 || nFing >= 16) return;
        fi = nFing++;
    }
    fing[fi][0] = id;
    fing[fi][1] = x;
    fing[fi][2] = y;
}

void in_wheel_add(double d) { wheelSum += d; }

static void keyDown(SDL_Keysym ks, int repeat) {
    char nm[4][24];
    int n;
    keyNames(ks, nm, &n);
    int hi = -1;
    for (int i = 0; i < nHeld; i++)
        if (held[i].sc == ks.scancode) hi = i;
    if (hi < 0 && nHeld < 64) hi = nHeld++;
    if (hi >= 0) {
        held[hi].sc = ks.scancode;
        held[hi].n = n;
        memcpy(held[hi].names, nm, sizeof nm);
    }
    if (!repeat)
        for (int q = 0; q < n; q++) {
            int ti = -1;
            for (int i = 0; i < nTaps; i++)
                if (!strcmp(taps[i].name, nm[q])) ti = i;
            if (ti < 0 && nTaps < 64) ti = nTaps++;
            if (ti >= 0) {
                snprintf(taps[ti].name, 24, "%s", nm[q]);
                taps[ti].f = RT_FRAME;
            }
        }
}

static void keyUp(SDL_Keysym ks) {
    for (int i = 0; i < nHeld; i++)
        if (held[i].sc == ks.scancode) {
            held[i] = held[--nHeld];
            return;
        }
}

static void ptrDown(int b, int id, double x, double y) {
    if (!b) gfx_sld_ptr(0, id, x, y);
    mIn = 1;
    mx = x;
    my = y;
    pDown[b]++;
    tapF[b] = RT_FRAME;
    pSX[b] = x;
    pSY[b] = y;
    if (nDown[b] < 16) {
        downAt[b][nDown[b]][0] = id;
        downAt[b][nDown[b]][1] = x;
        downAt[b][nDown[b]][2] = y;
        downAt[b][nDown[b]][3] = (double)RT_FRAME;
        nDown[b]++;
    }
    int pi = -1;
    for (int i = 0; i < nPtrs[b]; i++)
        if ((int)ptrs[b][i][0] == id) pi = i;
    if (pi < 0 && nPtrs[b] < 16) pi = nPtrs[b]++;
    if (pi >= 0) {
        ptrs[b][pi][0] = id;
        ptrs[b][pi][1] = x;
        ptrs[b][pi][2] = y;
    }
    plog(b, id, 'd', x, y);
}

static void ptrMove(int id, double x, double y) {
    gfx_sld_ptr(1, id, x, y);
    for (int b = 0; b < 2; b++)
        for (int i = 0; i < nPtrs[b]; i++)
            if ((int)ptrs[b][i][0] == id) {
                ptrs[b][i][1] = x;
                ptrs[b][i][2] = y;
                plog(b, id, 'm', x, y);
            }
}

static void ptrUp(int b, int id, double x, double y) {
    if (!b) gfx_sld_ptr(2, id, x, y);
    int had = 0;
    for (int i = 0; i < nPtrs[b]; i++)
        if ((int)ptrs[b][i][0] == id) {
            had = 1;
            ptrs[b][i][0] = ptrs[b][nPtrs[b] - 1][0];
            ptrs[b][i][1] = ptrs[b][nPtrs[b] - 1][1];
            ptrs[b][i][2] = ptrs[b][nPtrs[b] - 1][2];
            nPtrs[b]--;
            break;
        }
    if (had) plog(b, id, 'u', x, y);
    pDown[b] = pDown[b] > 0 ? pDown[b] - 1 : 0;
    int di = -1;
    for (int i = 0; i < nDown[b]; i++)
        if ((int)downAt[b][i][0] == id) di = i;
    if (di < 0) return;
    double dx = downAt[b][di][1], dy = downAt[b][di][2];
    long df = (long)downAt[b][di][3];
    downAt[b][di][0] = downAt[b][nDown[b] - 1][0];
    downAt[b][di][1] = downAt[b][nDown[b] - 1][1];
    downAt[b][di][2] = downAt[b][nDown[b] - 1][2];
    downAt[b][di][3] = downAt[b][nDown[b] - 1][3];
    nDown[b]--;
    mx = x;
    my = y;
    if (nClick[b] == 32) {
        memmove(clickLog[b], clickLog[b] + 1, sizeof(Click) * 31);
        nClick[b]--;
    }
    Click *k = &clickLog[b][nClick[b]++];
    k->dx = dx;
    k->dy = dy;
    k->ux = x;
    k->uy = y;
    k->t = perf_now();
    k->f = RT_FRAME;
    k->df = df;
}

/* 입력 하나를 넣음 (--keys · Emulator 의 재생 · 매크로) — key = 키 이름 · click@x;y · rclick@x;y · move@x;y · wheel@n · text@글자
 * · touch@ · tmove@ */
static const char *codeAlias(const char *k) { /* 한 글자 키의 다른 이름 (keyNames 의 CODE 와 같음) */
    static const char *const A[][2] = {{",", "comma"}, {".", "period"},      {"/", "slash"},        {";", "semicolon"},
                                       {"'", "quote"}, {"[", "bracketleft"}, {"]", "bracketright"}, {"-", "minus"},
                                       {"=", "equal"}, {NULL, NULL}};
    for (int i = 0; A[i][0]; i++)
        if (!strcmp(A[i][0], k)) return A[i][1];
    return NULL;
}

void rd_inject(const char *key, int down) {
    if ((key[0] == 'p' || key[0] == 'a') && pad_inject(key, down)) return;
    if (!strncmp(key, "move@", 5)) {
        double x = 0, y = 0;
        sscanf(key + 5, "%lf;%lf", &x, &y);
        mIn = 1;
        mx = x;
        my = y;
        ptrMove(1, x, y);
        return;
    }
    /* text@글자 — jaw.textInput 의 시험 (입력기 대신) */
    if (!strncmp(key, "text@", 5)) {
        if (down) {
            if (gfx_inb_focus()) gfx_inb_text(key + 5);
            else ti_append(key + 5);
        }
        return;
    }
    if (!strcmp(key, "enter") && down) {
        if (gfx_inb_focus()) gfx_inb_key(INK_ENTER, 0, 0);
        else ti_enter();
    }
    if (down && gfx_inb_focus()) {
        static const char *const KN[] = {"left",      "right",  "up", "down", "home",  "end",
                                         "backspace", "delete", NULL, "tab",  "escape"};
        for (int i = 0; i < 11; i++)
            if (KN[i] && !strcmp(KN[i], key)) gfx_inb_key(i + 1, 0, 0);
    }
    /* look@x;y — 잡은 마우스가 움직인 양 */
    if (!strncmp(key, "look@", 5)) {
        double x = 0, y = 0;
        if (down) {
            sscanf(key + 5, "%lf;%lf", &x, &y);
            lkmMove(x, y);
            LKM.inj = LKM.want;
        }
        return;
    }
    if (!strncmp(key, "wheel@", 6)) {
        if (down) wheelSum += atof(key + 6);
        return;
    } /* wheel@칸 — can.Wheel 의 시험 */
    /* touch@번호;x;y (:d 닿음 · :u 뗌) · tmove@번호;x;y — 손가락 시험 (화면 단위) */
    if (!strncmp(key, "touch@", 6) || !strncmp(key, "tmove@", 6)) {
        int fid = 0;
        double x = 0, y = 0;
        sscanf(key + 6, "%d;%lf;%lf", &fid, &x, &y);
        fid += 2;
        int kind = key[0] == 't' && key[1] == 'm' ? 0 : down ? 1 : 2;
        fingSet(fid, x, y, kind);
        if (kind == 1) ptrDown(0, fid, x, y);
        else if (kind == 0) {
            mx = x;
            my = y;
            ptrMove(fid, x, y);
        } else ptrUp(0, fid, x, y);
        return;
    }
    if (!strncmp(key, "rclick@", 7)) { /* rclick@x;y — 오른쪽 단추 */
        double x = 0, y = 0;
        sscanf(key + 7, "%lf;%lf", &x, &y);
        if (down) ptrDown(1, 1, x, y);
        else ptrUp(1, 1, x, y);
        return;
    }
    if (!strncmp(key, "click@", 6)) { /* click@x;y (화면 단위) */
        double x = 0, y = 0;
        sscanf(key + 6, "%lf;%lf", &x, &y);
        if (down) {
            gfx_inb_ptr(0, x, y);
            ptrDown(0, 1, x, y);
        }
        /* 링크 [[…]] 도 */
        else {
            gfx_inb_ptr(2, x, y);
            ptrUp(0, 1, x, y);
            int pw, ph;
            pixSize(&pw, &ph);
            double u = unitPx();
            linkClick(x * u + pw / 2.0, ph / 2.0 - y * u);
        }
        return;
    }
    int hi = -1;
    for (int q = 0; q < nHeld; q++)
        if ((held[q].n && !strcmp(held[q].names[0], key))) hi = q;
    if (down) {
        if (!strncmp(key, "esc", 3)) LKM.inj = 0;
        if (hi < 0 && nHeld < 64) hi = nHeld++;
        if (hi >= 0) {
            held[hi].sc = 100000 + hi;
            held[hi].n = 1;
            snprintf(held[hi].names[0], 24, "%s", key);
            const char *al = codeAlias(key);
            if (al) {
                snprintf(held[hi].names[1], 24, "%s", al);
                held[hi].n = 2;
            }
        }
        int ti = -1;
        for (int q = 0; q < nTaps; q++)
            if (!strcmp(taps[q].name, key)) ti = q;
        if (ti < 0 && nTaps < 64) ti = nTaps++;
        if (ti >= 0) {
            snprintf(taps[ti].name, 24, "%s", key);
            taps[ti].f = RT_FRAME;
        }
    } else if (hi >= 0) held[hi] = held[--nHeld];
}

/* 테스트용: --keys "ms:키:d|u,…" (ms = 창이 열린 때부터) */
typedef struct {
    double t;
    char key[96];
    int down;
    int done;
} KS;

static KS *ks;
static int nks, ksParsed;

static void keyScript(void) {
    if (!RT_OPT.keys) return;
    if (!ksParsed) {
        ksParsed = 1;
        char *s = jb_strdup(RT_OPT.keys), *save = NULL;
        for (char *tok = strtok_r(s, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
            ks = jb_realloc(ks, sizeof(KS) * (nks + 1));
            KS *k = &ks[nks];
            memset(k, 0, sizeof *k);
            char *a = strchr(tok, ':');
            if (!a) continue;
            *a = 0;
            char *b = strchr(a + 1, ':');
            if (!b) continue;
            *b = 0;
            k->t = atof(tok);
            snprintf(k->key, sizeof k->key, "%s", a + 1);
            k->down = b[1] != 'u';
            nks++;
        }
    }
    /* 시각은 창이 열린 뒤 첫 프레임부터 (CI 에서 창이 늦게 열려도 밀린 입력이 한꺼번에 일어나지 않게) */
    static double t0;
    if (!t0) t0 = perf_now();
    double now = perf_now() - t0;
    for (int i = 0; i < nks; i++) {
        if (ks[i].done || now < ks[i].t) continue;
        ks[i].done = 1;
        rd_inject(ks[i].key, ks[i].down);
    }
}

static int shotDone;

void rd_poll(void) {
    (void)fN;
    if (!opened) return;
    if (wantOpen) reallyOpen();
    keyScript();
    EMU(emu_poll());
#ifndef JB_WASM
    emu_capture_guard(win, GLON);
    if (LKM.on && (RT_PAUSE || EMU_EDIT)) lkmSet(0);
    if (LKM.req) {
        LKM.req = 0;
        if (!LKM.want || (win && (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) && !RT_PAUSE && !EMU_EDIT))
            lkmSet(LKM.want);
    }
    /* 멈춘 동안 돌린 시점 → 계속하면 게임 카메라 */
    if (EMU_CAMAUTO && !RT_PAUSE && !EMU_EDIT && !EMU_FREE) {
        EMU_CAMAUTO = 0;
        if (EMU_CAM_ON) {
            EMU_CAM_ON = 0;
            EMU_SEQ++;
        }
    }
#endif
    pad_begin();
    SDL_Event e;
    double hs = 0; /* JDH_FRAMELOG: 입력 시간 나눔 — SDL 펌프 (창 메시지 · 드라이버) · 이벤트 하나 처리 최대 */
    while (1) {
        double t0 = FL_ON > 0 ? perf_now() : 0;
        if (hs > 0 && t0 - hs > RD_PIN[2]) RD_PIN[2] = t0 - hs;
        int got = SDL_PollEvent(&e);
        if (FL_ON > 0) {
            hs = perf_now();
            RD_PIN[1] += hs - t0;
        }
        if (!got) break;
        if (FL_ON > 0) {
            RD_PIN[0]++;
            if (e.type == SDL_MOUSEMOTION) RD_PIN[3]++;
        }
#ifndef JB_WASM
        if (pad_event(&e, !emu_live_input() ? 2 : EMU_EDIT ? 1 : 0)) continue;
        /* Emulator 탭 안: F11 = 전체화면 (게임에는 안 넘김) */
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_F11 && emu_embedded() && emu_active()) {
            if (!e.key.repeat) {
                void emu_full_req(void);
                emu_full_req();
            }
            continue;
        }
        /* Alt+R = 매크로 녹화 시작 / 끝 (게임에는 안 넘김) */
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_r && (e.key.keysym.mod & KMOD_ALT) && emu_embedded()) {
            if (!e.key.repeat) {
                void emu_rec_req(void);
                emu_rec_req();
            }
            continue;
        }
        /* Alt+Space = 일시 정지 (게임에는 안 넘김) */
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_SPACE && (e.key.keysym.mod & KMOD_ALT)) {
            if (!e.key.repeat) {
                void emu_toggle_pause(void);
                emu_toggle_pause();
            }
            continue;
        }
        /* 지점까지 재생하는 동안은 실제 입력을 받지 않음 */
        if (!emu_live_input() &&
            (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP || e.type == SDL_TEXTINPUT || e.type == SDL_TEXTEDITING ||
             e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP ||
             e.type == SDL_MOUSEWHEEL || e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION ||
             e.type == SDL_FINGERUP))
            continue;
        /* 우클릭 · 가운데 클릭 = 오버레이 · 멈춘 동안 끌기 = 시점 돌리기 · 휠 = 가까이 */
        if (!EMU_EDIT && emu_active()) {
            int b = e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP ? e.button.button : 0;
            /* 우클릭을 쓰는 프로그램이 도는 동안은 게임으로 (오버레이는 멈춘 동안 · 카메라를 벗어난 동안) */
            int toGame = b == SDL_BUTTON_RIGHT &&
                         (e.type == SDL_MOUSEBUTTONUP ? pDown[1] > 0 : P.rmb && !RT_PAUSE && !EMU_FREE);
            if ((b == SDL_BUTTON_RIGHT && !toGame) || b == SDL_BUTTON_MIDDLE) {
                rd_emu_mouse((b == SDL_BUTTON_RIGHT ? 3 : 5) + (e.type == SDL_MOUSEBUTTONUP), e.button.x, e.button.y,
                             1);
                continue;
            }
            if (e.type == SDL_MOUSEMOTION && GD.drag) {
                rd_emu_mouse(1, e.motion.x, e.motion.y, 1);
                if (GD.moved) continue;
            }
            /* 카메라 벗어남: 왼쪽은 시점 (게임에 안 넘김) */
            if (EMU_FREE && gfx_oje() && (b == SDL_BUTTON_LEFT || (e.type == SDL_MOUSEMOTION && GD.drag))) {
                rd_emu_mouse(b ? (e.type == SDL_MOUSEBUTTONUP ? 2 : 0) : 1, b ? e.button.x : e.motion.x,
                             b ? e.button.y : e.motion.y, 1);
                continue;
            }
            if (e.type == SDL_MOUSEWHEEL && (RT_PAUSE || EMU_FREE) && gfx_oje()) {
                double d = e.wheel.preciseY;
                if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d;
                rd_emu_mouse(7, d, 0, 1);
                continue;
            }
        }
        /* 편집 모드: 마우스 · 키는 게임에 넘기지 않음 (W 옮기기 · E 돌리기 · R 크기 · T 피벗 · Esc 고르기 풀기 ·
         * 오른쪽 위 단추 넷도 같음) */
        if (EMU_EDIT) {
            int wd = 0;
            if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) {
                int up = e.type == SDL_MOUSEBUTTONUP, b = e.button.button;
                rd_emu_mouse(b == SDL_BUTTON_RIGHT    ? 3 + up
                             : b == SDL_BUTTON_MIDDLE ? 5 + up
                             : up                     ? 2
                                                      : 0,
                             e.button.x, e.button.y, 1);
                wd = 1;
            } else if (e.type == SDL_MOUSEMOTION) {
                rd_emu_mouse(1, e.motion.x, e.motion.y, 1);
                wd = 1;
            } else if (e.type == SDL_MOUSEWHEEL) {
                double d = e.wheel.preciseY;
                if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d;
                rd_emu_mouse(7, d, 0, 1);
                wd = 1;
            }
            /* Esc = 오버레이 닫기 */
            else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE && EMU_OVL) {
                emuOvlClose();
                emu_dirty();
                wd = 1;
            } else if (e.type == SDL_KEYDOWN) {
                SDL_Keycode k = e.key.keysym.sym;
                const char *t = k == SDLK_w        ? "tool move"
                                : k == SDLK_e      ? "tool rot"
                                : k == SDLK_r      ? "tool scale"
                                : k == SDLK_t      ? "tool pivot"
                                : k == SDLK_ESCAPE ? "sel"
                                                   : NULL;
                if (t) {
                    char rep[64];
                    gfx_emu_cmd(t, rep, sizeof rep);
                    emu_dirty();
                }
                wd = 1;
            } else if (e.type == SDL_KEYUP || e.type == SDL_TEXTINPUT || e.type == SDL_TEXTEDITING ||
                       e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP)
                wd = 1;
            if (wd) continue;
        }
        /* Emulator 입력 기록 (JDH_RUN_REC) */
        if ((e.type == SDL_KEYDOWN && !e.key.repeat) || e.type == SDL_KEYUP) {
            char nm[4][24];
            int n;
            keyNames(e.key.keysym, nm, &n);
            if (n) emu_key(nm[0], e.type == SDL_KEYDOWN);
        }
        if (e.type == SDL_TEXTINPUT && (ti_on() || gfx_inb_focus()) && !(SDL_GetModState() & KMOD_CTRL))
            emu_text(e.text.text);
#endif
#ifndef JB_WASM
        if (pg_on() && ren && pageEvent(&e)) continue; /* PageJaw: 스크롤 · 단추 · 링크 (게임 칸 밖) */
#endif
        switch (e.type) {
            case SDL_QUIT: {
                extern void comp_release_all(void);
                comp_release_all();
            }
                fflush(stdout);
                au_stop_all();
                _exit(0);
            case SDL_KEYDOWN: keyDown(e.key.keysym, e.key.repeat);
#ifndef JB_WASM
                if (LKM.on && e.key.keysym.sym == SDLK_ESCAPE) lkmSet(0);
#endif
#ifndef JB_WASM /* wasm 은 wasm/jbw/ 의 글자 칸이 맡음 */
                if (gfx_inb_focus()) { /* Canvas 입력칸 (g03c) */
                    SDL_Keycode k = e.key.keysym.sym;
                    int ctl = (e.key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) != 0,
                        sh = (e.key.keysym.mod & KMOD_SHIFT) != 0;
                    int ik = k == SDLK_LEFT                             ? INK_LEFT
                             : k == SDLK_RIGHT                          ? INK_RIGHT
                             : k == SDLK_UP                             ? INK_UP
                             : k == SDLK_DOWN                           ? INK_DOWN
                             : k == SDLK_HOME                           ? INK_HOME
                             : k == SDLK_END                            ? INK_END
                             : k == SDLK_BACKSPACE                      ? INK_BS
                             : k == SDLK_DELETE                         ? INK_DEL
                             : (k == SDLK_RETURN || k == SDLK_KP_ENTER) ? INK_ENTER
                             : k == SDLK_TAB                            ? INK_TAB
                             : k == SDLK_ESCAPE                         ? INK_ESC
                             : ctl && k == SDLK_a                       ? INK_A
                             : ctl && k == SDLK_c                       ? INK_C
                             : ctl && k == SDLK_x                       ? INK_X
                             : ctl && k == SDLK_v                       ? INK_V
                                                                        : 0;
                    if (ik && !(ik == INK_ENTER && e.key.repeat)) gfx_inb_key(ik, ctl, sh);
                } else if (ti_on()) { /* jaw.textInput — Backspace · Enter · Ctrl+V · Ctrl+C (textin.c) */
                    SDL_Keycode k = e.key.keysym.sym;
                    int ctl = (e.key.keysym.mod & KMOD_CTRL) != 0;
                    if (k == SDLK_BACKSPACE) ti_backspace();
                    else if ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && !e.key.repeat) ti_enter();
                    else if (ctl && k == SDLK_v) {
                        extern char *jb_clip_get(Env * env, Node * c, int *st);
                        int st;
                        char *t = jb_clip_get(NULL, NULL, &st);
                        for (char *q = t; *q; q++)
                            if (*q == '\n' || *q == '\r' || *q == '\t') *q = ' ';
                        ti_append(t);
                        free(t);
                    } else if (ctl && k == SDLK_c) {
                        extern int jb_clip_set(const char *s);
                        char *t = ti_text();
                        jb_clip_set(t);
                        free(t);
                    }
                }
#endif
                break;
#ifndef JB_WASM
            case SDL_TEXTINPUT:
                if (SDL_GetModState() & KMOD_CTRL) break;
                if (gfx_inb_focus()) gfx_inb_text(e.text.text);
                else if (ti_on()) ti_append(e.text.text);
                break;
            case SDL_TEXTEDITING:
                if (gfx_inb_focus()) gfx_inb_comp(e.edit.text);
                else ti_compose(e.edit.text);
                break;
#endif
            case SDL_KEYUP: keyUp(e.key.keysym); break;
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_LEAVE) mIn = 0;
                else if (e.window.event == SDL_WINDOWEVENT_ENTER) mIn = 1;
                else if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    nHeld = 0;
                    nTaps = 0;
#ifndef JB_WASM
                    if (LKM.on) lkmSet(0);
#endif
                }
                break;
            case SDL_MOUSEMOTION: {
                double x, y;
#ifndef JB_WASM
                if (LKM.on) {
                    double x0, y0;
                    toUnits(0, 0, &x0, &y0);
                    toUnits(e.motion.xrel * 16, e.motion.yrel * 16, &x, &y);
                    x = (x - x0) / 16;
                    y = (y - y0) / 16;
                    lkmMove(x, y);
                    mIn = 1;
                    char k[64];
                    snprintf(k, sizeof k, "look@%.2f;%.2f", x, y);
                    EMU(emu_key(k, 1));
                    break;
                }
#endif
                toUnits(e.motion.x, e.motion.y, &x, &y);
                EMU(emu_ptr(0, x, y));
                mIn = 1;
                mx = x;
                my = y;
                gfx_inb_ptr(1, x, y);
                ptrMove(1, x, y);
                break;
            }
            case SDL_MOUSEBUTTONDOWN:
                if (e.button.button == SDL_BUTTON_LEFT) {
                    double x, y;
                    toUnits(e.button.x, e.button.y, &x, &y);
#ifndef JB_WASM
                    /* 풀린 뒤 화면을 누름 = 다시 잡음 */
                    if (LKM.want && !LKM.on) {
                        lkmSet(1);
                        if (LKM.on) {
                            mx = my = 0;
                            break;
                        }
                    }
#endif
                    if (rd_locked()) x = y = 0;
                    EMU(emu_ptr(1, x, y));
                    gfx_inb_ptr(0, x, y);
                    ptrDown(0, 1, x, y);
                    lkDX = e.button.x;
                    lkDY = e.button.y;
                } else if (e.button.button == SDL_BUTTON_RIGHT) {
                    double x, y;
                    toUnits(e.button.x, e.button.y, &x, &y);
                    if (rd_locked()) x = y = 0;
                    EMU(emu_ptr(3, x, y));
                    ptrDown(1, 1, x, y);
                }
                break;
            case SDL_MOUSEBUTTONUP:
                if (e.button.button == SDL_BUTTON_LEFT) {
                    double x, y;
                    toUnits(e.button.x, e.button.y, &x, &y);
                    if (rd_locked()) x = y = 0;
                    EMU(emu_ptr(2, x, y));
                    gfx_inb_ptr(2, x, y);
                    ptrUp(0, 1, x, y);
                    if (nLH && abs(e.button.x - lkDX) + abs(e.button.y - lkDY) < 12) {
                        int w = 1, h = 1, pw, ph;
                        if (win) SDL_GetWindowSize(win, &w, &h);
                        pixSize(&pw, &ph);
                        linkClick(e.button.x * (double)pw / (w ? w : 1), e.button.y * (double)ph / (h ? h : 1));
                    }
                } else if (e.button.button == SDL_BUTTON_RIGHT && pDown[1] > 0) {
                    double x, y;
                    toUnits(e.button.x, e.button.y, &x, &y);
                    if (rd_locked()) x = y = 0;
                    EMU(emu_ptr(4, x, y));
                    ptrUp(1, 1, x, y);
                }
                break;
            case SDL_MOUSEWHEEL: { /* 1 = 휠 한 칸 위 (터치패드는 소수 · 뒤집힌 설정이면 되돌림) */
#ifdef JB_WASM
                double d = e.wheel.preciseY;
#else
                double d = e.wheel.preciseY;
                if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d;
#endif
                EMU(emu_wheel(d));
                wheelSum += d;
                break;
            }
            case SDL_FINGERDOWN:
            case SDL_FINGERMOTION:
            case SDL_FINGERUP: {
                int pw, ph;
                pixSize(&pw, &ph);
                double u = unitPx(), fx = e.tfinger.x * pw, fy = e.tfinger.y * ph;
                /* PageJaw 게임 칸 */
                if (PGV.w && ren && pg_on()) {
                    int ow, oh;
                    SDL_GetRendererOutputSize(ren, &ow, &oh);
                    PGV.on = 1;
                    pixSize(&pw, &ph);
                    u = unitPx();
                    PGV.on = 0;
                    fx = e.tfinger.x * ow - PGV.x;
                    fy = e.tfinger.y * oh - PGV.y;
                }
                double x = (fx - pw / 2.0) / u, y = (ph / 2.0 - fy) / u;
                int id = 2 + (int)(e.tfinger.fingerId & 0xffff);
                fingSet(id, x, y, e.type == SDL_FINGERDOWN ? 1 : e.type == SDL_FINGERUP ? 2 : 0);
                if (LKM.want) {
                    if (e.type == SDL_FINGERDOWN) LKM.fid = id;
                    else if (id == LKM.fid) lkmMove(x - LKM.fx, y - LKM.fy);
                    if (id == LKM.fid) {
                        LKM.fx = x;
                        LKM.fy = y;
                    }
                }
                if (e.type == SDL_FINGERDOWN) {
                    ptrDown(0, id, x, y);
                    lkFX = e.tfinger.x;
                    lkFY = e.tfinger.y;
                } else if (e.type == SDL_FINGERMOTION) {
                    mx = x;
                    my = y;
                    ptrMove(id, x, y);
                } else {
                    ptrUp(0, id, x, y);
                    if (nLH && fabs(e.tfinger.x - lkFX) * pw + fabs(e.tfinger.y - lkFY) * ph < 12)
                        linkClick(e.tfinger.x * pw, e.tfinger.y * ph);
                }
                break;
            }
        }
    }
#ifdef JB_WASM
    pad_end(0);
#else
    pad_end(!emu_live_input() ? 2 : EMU_EDIT ? 1 : 0);
#endif
    static double shotT0;
    if (RT_OPT.shot && !shotT0) shotT0 = rt_mono();
#ifndef JB_WASM
    /* run 이 모두 자거나 끝난 뒤 (시작 코드가 다 그린 화면) · 계속 도는 run 이 있으면 실제 3 초 뒤 */
    extern volatile int RT_RUNACT;
    /* 50 ms 이하 = 시작 화면 (Emulator 미리보기) 만 · 그 밖 (시험의 --shot-at 4000 등) 은 예전 그대로 */
    int shotReady = RT_OPT.shotAt > 50 || (__atomic_load_n(&RT_RUNACT, __ATOMIC_ACQUIRE) <= 0 && RT_FRAME >= 1) ||
                    rt_mono() - shotT0 > RT_OPT.shotAt + 3000;
#else
    int shotReady = 1;
#endif
#ifndef JB_WASM
    { /* (개발용) JDH_SEQ=폴더:시작ms:장수 — 시작 시각부터 매 프레임 그 폴더에 f0000.png … (깜빡임 · 끊김 찾기) */
        static int sq = -1, sqN, sqI;
        static double sqT;
        static char sqD[512];
        if (sq < 0) {
            const char *e = getenv("JDH_SEQ");
            sq = 0;
            if (e) {
                const char *c1 = strchr(e, ':');
                if (c1 && (size_t)(c1 - e) < sizeof sqD) {
                    memcpy(sqD, e, c1 - e);
                    sqD[c1 - e] = 0;
                    sqT = atof(c1 + 1);
                    const char *c2 = strchr(c1 + 1, ':');
                    sqN = c2 ? atoi(c2 + 1) : 60;
                    sq = 1;
                }
            }
        }
        if (sq && sqI < sqN && perf_now() >= sqT) {
            char fn[600];
            snprintf(fn, sizeof fn, "%s/f%04d.png", sqD, sqI++);
            rd_shot(fn);
            if (sqI >= sqN) {
                fflush(stdout);
                _exit(0);
            }
        }
    }
#endif
    if (RT_OPT.shot && !shotDone && perf_now() >= RT_OPT.shotAt && shotReady) {
        shotDone = 1;
        rd_paint();
        if (!rd_shot(RT_OPT.shot)) fprintf(stderr, "화면을 저장하지 못했습니다\n");
        fflush(stdout);
        _exit(0);
    }
}
