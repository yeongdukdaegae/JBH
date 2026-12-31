/* 게임패드 — jaw.isPadInput("a"(, 번호)) · jaw.pad.LX … (둘째 ~ 넷째 패드 = jaw.pad2 · pad3 · pad4) ·
 *   jaw.padRumble(세기(, 번호)) for ms
 *   EXE = SDL_GameController (Xbox · DualSense · Switch · Steam Deck …) · HTML · APK = 브라우저 navigator.getGamepads
 *     (wasm/jbw/ pad_poll)
 *   프로그램이 패드 명령을 쓸 때만 (P.pad) 켬. 상태는 rd_poll 에서만 바뀜 · 위로 민 스틱 = + (화면의 위와 같음)
 *   기록 · 매크로 · --keys 의 이름: 버튼 "pad1.a" · 연결 "pad1.on" · 축 "axis@1;LX;0.5" */
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"
#define PADS 4
static const char *const BN[17] = {"a",  "b",  "x",    "y",    "lb",    "rb", "back", "start", "ls",
                                   "rs", "up", "down", "left", "right", "lt", "rt",   NULL};
static const char *const AN[7] = {"LX", "LY", "RX", "RY", "LT", "RT", NULL};

/* raw = 기기 값 · lv = 마지막에 넘긴 기기 값 · ax = 게임이 읽는 값 */
typedef struct {
    void *gc;
    int id, live, inj;
    unsigned held;
    int tapF[16];
    float raw[6], lv[6], ax[6];
} Pad;

static Pad PD[PADS];
static int started;

static struct {
    double k, end, next;
    int req;
} RUM[PADS];

int pad_btn(const char *n) {
    for (int i = 0; BN[i]; i++)
        if (!strcmp(BN[i], n)) return i;
    return -1;
}

int pad_axis(const char *n) {
    for (int i = 0; AN[i]; i++)
        if (!strcmp(AN[i], n)) return i;
    return !strcmp(n, "on") ? 6 : -1;
}

int pad_name(const char *n) { /* "pad" · "pad.LX" = 0 (첫째) · "pad2" · "pad2.LX" = 1 … · 패드 이름이 아니면 -1 */
    if (strncmp(n, "pad", 3)) return -1;
    int p = 0;
    n += 3;
    if (*n >= '2' && *n < '1' + PADS) p = *n++ - '1';
    return !*n || *n == '.' ? p : -1;
}

static void note(const char *k, int down) {
#ifndef JB_WASM
    emu_key(k, down);
#else
    (void)k;
    (void)down;
#endif
}

static void setBtn(int p, int b, int down) {
    Pad *d = &PD[p];
    if (down) {
        if (!(d->held >> b & 1)) d->tapF[b] = RT_FRAME + 1;
        d->held |= 1u << b;
    } else d->held &= ~(1u << b);
}

static void liveBtn(int p, int b, int down) {
    if ((int)(PD[p].held >> b & 1) == !!down) return;
    setBtn(p, b, down);
    char k[24];
    snprintf(k, sizeof k, "pad%d.%s", p + 1, BN[b]);
    note(k, down);
}

static void setAx(int p, int a, double v) { /* 방아쇠는 버튼 lt · rt 도 (30% 부터 · 25% 아래에서 뗌) */
    PD[p].ax[a] = (float)v;
    if (a >= 4) {
        int b = 10 + a, on = PD[p].held >> b & 1;
        if (!on && v >= 0.3) setBtn(p, b, 1);
        else if (on && v < 0.25) setBtn(p, b, 0);
    }
}

static void plug(int p, int on) {
    char k[24];
    snprintf(k, sizeof k, "pad%d.on", p + 1);
    if (on) {
        PD[p].live = 1;
        note(k, 1);
        return;
    }
    for (int b = 0; b < 14; b++) liveBtn(p, b, 0);
    for (int a = 0; a < 6; a++) {
        PD[p].raw[a] = PD[p].lv[a] = 0;
        if (PD[p].ax[a] != 0) {
            setAx(p, a, 0);
            char q[40];
            snprintf(q, sizeof q, "axis@%d;%s;0", p + 1, AN[a]);
            note(q, 1);
        }
    }
    PD[p].live = 0;
    note(k, 0);
}

static float dead1(double v) {
    v = (v - 0.04) / 0.94;
    return (float)(v < 0 ? 0 : v > 1 ? 1 : v);
}

static void shape(const float *r, float *o) { /* 가운데 떨림을 없앰 (스틱 15% · 방아쇠 4%) — 그 바깥을 0 ~ 1 로 */
    for (int s = 0; s < 4; s += 2) {
        double x = r[s], y = r[s + 1], m = sqrt(x * x + y * y), k = m <= 0.15 ? 0 : (m - 0.15) / 0.80;
        if (k > 1 && m <= 1.0001) k = 1;
        else if (k > m) k = m;
        double X = m > 0 ? x / m * k : 0, Y = m > 0 ? y / m * k : 0;
        o[s] = (float)(round((X < -1 ? -1 : X > 1 ? 1 : X) * 1000) / 1000);
        o[s + 1] = (float)(round((Y < -1 ? -1 : Y > 1 ? 1 : Y) * 1000) / 1000);
    }
    for (int a = 4; a < 6; a++) o[a] = (float)(round(dead1(r[a]) * 1000) / 1000);
}

static void commit(int block) { /* 한 프레임에 한 번: 움직인 축만 */
    for (int p = 0; p < PADS; p++) {
        float o[6];
        shape(PD[p].raw, o);
        for (int a = 0; a < 6; a++)
            if (o[a] != PD[p].lv[a]) {
                if (block && o[a] != 0) continue;
                PD[p].lv[a] = o[a];
                setAx(p, a, o[a]);
                char k[40];
                snprintf(k, sizeof k, "axis@%d;%s;%g", p + 1, AN[a], o[a]);
                note(k, 1);
            }
    }
}

/* 넣은 입력 (기록 재생 · 매크로 · --keys) — 패드 이름이 아니면 0 */
int pad_inject(const char *key, int down) {
    int p = 0, n = 0;
    char a[8];
    double v = 0;
    if (!strncmp(key, "axis@", 5)) {
        if (sscanf(key + 5, "%d;%7[A-Z];%lf", &p, a, &v) != 3 || p < 1 || p > PADS) return 1;
        int k = pad_axis(a);
        if (k < 0 || k > 5) return 1;
        if (v != 0) PD[p - 1].inj = 1;
        setAx(p - 1, k, v < -1 ? -1 : v > 1 ? 1 : v);
        return 1;
    }
    if (strncmp(key, "pad", 3) || sscanf(key + 3, "%d.%n", &p, &n) != 1 || !n || p < 1 || p > PADS) return 0;
    const char *b = key + 3 + n;
    if (!strcmp(b, "on")) {
        PD[p - 1].inj = down;
        if (!down) {
            PD[p - 1].held = 0;
            memset(PD[p - 1].ax, 0, sizeof PD[p - 1].ax);
        }
        return 1;
    }
    int k = pad_btn(b);
    if (k < 0) return 0;
    if (down) PD[p - 1].inj = 1;
    setBtn(p - 1, k, down);
    return 1;
}

int pad_down(int b, int p) { /* p = 1 ~ 4 · 프레임보다 짧게 누른 것도 한 번은 보임 */
    Pad *d = &PD[p - 1];
    return (d->held >> b & 1) || (d->tapF[b] && RT_FRAME + 1 <= d->tapF[b] + 1);
}

/* k = (번호 - 1) * 7 + 축 */
double pad_value(int k) {
    const Pad *d = &PD[k / 7];
    k %= 7;
    return k == 6 ? (d->live || d->inj) : d->ax[k];
}

void pad_rumble(double k, double ms, int p) {
    RUM[p - 1].k = k;
    RUM[p - 1].end = perf_now() + ms;
    RUM[p - 1].req = 1;
}
#ifdef JB_WASM
extern __attribute__((import_module("jbwg"), import_name("pad_poll"))) void jbwg_pad_poll(float *out);
extern __attribute__((import_module("jbwg"), import_name("pad_rumble"))) void jbwg_pad_rumble(double k, double ms,
                                                                                              int p);

static void rumbleNow(double k, double ms, int p) { jbwg_pad_rumble(k, ms, p); }
#else
static void rumbleNow(double k, double ms, int p) {
    if (PD[p].gc && emu_live_input())
        SDL_GameControllerRumble(PD[p].gc, (Uint16)(k * 65535), (Uint16)(k * 65535), (Uint32)ms);
}

/* 시험용: JDH_PADTEST="ms:a:d,ms:axis2=-20000:d,ms:off:d" = SDL 의 가상 패드 (진짜 기기와 같은 길) · 둘째 패드는
 * JDH_PADTEST2 */
static struct {
    SDL_Joystick *j;
    int idx, tried;
    const char *s;
    double t0;
} VT[2];

static void vtest1(int q) {
    if (!VT[q].tried) {
        VT[q].tried = 1;
        VT[q].s = getenv(q ? "JDH_PADTEST2" : "JDH_PADTEST");
        if (VT[q].s && *VT[q].s) {
            VT[q].idx = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                                  SDL_CONTROLLER_BUTTON_MAX, 0);
            VT[q].j = VT[q].idx >= 0 ? SDL_JoystickOpen(VT[q].idx) : NULL;
            VT[q].t0 = perf_now();
            for (int a = 4; VT[q].j && a < 6; a++) SDL_JoystickSetVirtualAxis(VT[q].j, a, -32768);
            if (!VT[q].j) printf("⚠ 가상 패드: %s\n", SDL_GetError());
        }
    }
    while (VT[q].j && VT[q].s && *VT[q].s) {
        double t = 0;
        char k[24] = "", d = 0;
        int n = 0;
        if (sscanf(VT[q].s, "%lf:%23[^:]:%c%n", &t, k, &d, &n) != 3) {
            VT[q].s = NULL;
            break;
        }
        if (perf_now() - VT[q].t0 < t) break;
        VT[q].s += n;
        if (*VT[q].s == ',') VT[q].s++;
        int a, v;
        if (!strcmp(k, "off")) {
            SDL_JoystickDetachVirtual(VT[q].idx);
            VT[q].j = NULL;
        } else if (sscanf(k, "axis%d=%d", &a, &v) == 2) SDL_JoystickSetVirtualAxis(VT[q].j, a, (Sint16)v);
        else SDL_JoystickSetVirtualButton(VT[q].j, atoi(k), d == 'd');
    }
}

static void vtest(void) {
    vtest1(0);
    vtest1(1);
}

static int slotOf(int id) {
    for (int p = 0; p < PADS; p++)
        if (PD[p].gc && PD[p].id == id) return p;
    return -1;
}

static int btnOf(int b) {
    switch (b) {
        case SDL_CONTROLLER_BUTTON_A: return 0;
        case SDL_CONTROLLER_BUTTON_B: return 1;
        case SDL_CONTROLLER_BUTTON_X: return 2;
        case SDL_CONTROLLER_BUTTON_Y: return 3;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return 4;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return 5;
        case SDL_CONTROLLER_BUTTON_BACK: return 6;
        case SDL_CONTROLLER_BUTTON_START: return 7;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return 8;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return 9;
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return 10;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return 11;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return 12;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return 13;
    }
    return -1;
}

/* block: 1 = 편집 중 (새로 누르는 것만 막음) · 2 = 기록 재생 중 (모두 막음) */
int pad_event(void *ev, int block) {
    SDL_Event *e = ev;
    if (!started) return 0;
    if (e->type == SDL_CONTROLLERDEVICEADDED) {
        SDL_GameController *g = SDL_GameControllerOpen(e->cdevice.which);
        if (!g) return 1;
        int id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g)), p = 0;
        if (slotOf(id) >= 0) {
            SDL_GameControllerClose(g);
            return 1;
        }
        /* 빈 번호 가운데 가장 앞 */
        while (p < PADS && PD[p].gc) p++;
        if (p >= PADS) {
            SDL_GameControllerClose(g);
            return 1;
        }
        PD[p].gc = g;
        PD[p].id = id;
        plug(p, 1);
        return 1;
    }
    if (e->type == SDL_CONTROLLERDEVICEREMOVED) {
        int p = slotOf(e->cdevice.which);
        if (p >= 0) {
            SDL_GameControllerClose(PD[p].gc);
            PD[p].gc = NULL;
            plug(p, 0);
        }
        return 1;
    }
    if (e->type == SDL_CONTROLLERBUTTONDOWN || e->type == SDL_CONTROLLERBUTTONUP) {
        int p = slotOf(e->cbutton.which), b = btnOf(e->cbutton.button), dn = e->type == SDL_CONTROLLERBUTTONDOWN;
        if (p >= 0 && b >= 0 && block != 2 && !(block && dn)) liveBtn(p, b, dn);
        return 1;
    }
    if (e->type == SDL_CONTROLLERAXISMOTION) {
        int p = slotOf(e->caxis.which), a = e->caxis.axis;
        if (p < 0) return 1;
        double v = e->caxis.value / 32767.0;
        if (v < -1) v = -1;
        if (a == SDL_CONTROLLER_AXIS_LEFTX) PD[p].raw[0] = (float)v;
        else if (a == SDL_CONTROLLER_AXIS_LEFTY) PD[p].raw[1] = (float)-v;
        else if (a == SDL_CONTROLLER_AXIS_RIGHTX) PD[p].raw[2] = (float)v;
        else if (a == SDL_CONTROLLER_AXIS_RIGHTY) PD[p].raw[3] = (float)-v;
        else if (a == SDL_CONTROLLER_AXIS_TRIGGERLEFT) PD[p].raw[4] = (float)v;
        else if (a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) PD[p].raw[5] = (float)v;
        return 1;
    }
    return 0;
}
#endif
void pad_begin(void) { /* 이벤트를 꺼내기 전 */
    if (!P.pad) return;
#ifndef JB_WASM
    if (!started) {
        /* Emulator 탭: 게임 칸을 누르지 않아도 */
        started = 1;
        if (emu_embedded()) SDL_SetHint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1");
        if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
            started = 0;
            P.pad = 0;
            fprintf(stderr, "⚠ 게임패드를 쓸 수 없습니다: %s\n", SDL_GetError());
            return;
        }
    }
    vtest();
#endif
}

void pad_end(int block) { /* 이벤트를 다 꺼낸 뒤 */
    if (!P.pad) return;
#ifdef JB_WASM
    static const int WB[14] = {0, 1, 2, 3, 4, 5, 8, 9, 10, 11, 12, 13, 14, 15}; /* 브라우저 표준 배치의 번호 */
    float f[PADS * 8];
    memset(f, 0, sizeof f);
    jbwg_pad_poll(f);
    for (int p = 0; p < PADS; p++) {
        const float *q = f + p * 8;
        int on = q[0] > 0;
        if (on != PD[p].live) plug(p, on);
        if (!on) continue;
        unsigned bits = (unsigned)q[1];
        for (int b = 0; b < 14; b++) liveBtn(p, b, bits >> WB[b] & 1);
        PD[p].raw[0] = q[2];
        PD[p].raw[1] = -q[3];
        PD[p].raw[2] = q[4];
        PD[p].raw[3] = -q[5];
        PD[p].raw[4] = q[6];
        PD[p].raw[5] = q[7];
    }
#endif
    if (block != 2) commit(block);
    double now = perf_now();
    /* 긴 진동은 나누어 다시 (브라우저 한 번 5초까지) */
    for (int p = 0; p < PADS; p++)
        if (RUM[p].req || (RUM[p].next > 0 && now >= RUM[p].next)) {
            double left = RUM[p].end - now;
            RUM[p].req = 0;
            RUM[p].next = 0;
            if (left < 0) left = 0;
            if (left > 4000) {
                left = 4000;
                RUM[p].next = now + 3900;
            }
            double k = left > 0 ? RUM[p].k : 0;
            if (getenv("JDH_PADLOG")) printf("[pad%d] 진동 %.2f %.0f\n", p + 1, k, left);
            rumbleNow(k, left, p);
        }
}
