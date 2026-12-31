/* r10b_pointer.c — 화면 ↔ 장면 자리 · Emulator 편집 마우스
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- 입력 ---------- */
static long fN; /* 프레임 번호 (RT_FRAME 과 같음) */
/* 누르기 상태는 단추마다 따로: [0] 왼쪽 · 터치 · 펜 · [1] 오른쪽 */
static int pDown[2];
static long tapF[2] = {-9, -9};
static double mx, my;
static int mIn;
static int lkDX, lkDY;
static float lkFX, lkFY;
static Click clickLog[2][32];
static int nClick[2];
static PtrEv ptrLog[2][256];
static int nPtr[2];
static long pSeq;
static double ptrs[2][16][3];
static int nPtrs[2];
static double fing[16][3];
static int nFing; /* 화면에 닿은 손가락 (id · x · y) — 닿은 차례 · can.TouchCount · Touch1X … */
static double wheelSum; /* can.Wheel — 휠 · 터치패드 두 손가락 누적 (위 / 오므림 반대 = +) */

static struct {
    int sc;
    char names[4][24];
    int n;
} held[64];

static int nHeld;

static struct {
    char name[24];
    long f;
} taps[64];

static int nTaps;
static double downAt[2][16][4]; /* id, x, y, f */
static int nDown[2];

/* toUnits 의 반대 (UI 단위 → 창 좌표 · k = 단위 하나의 창 픽셀) */
void rd_units_win(double ux, double uy, double *x, double *y, double *k) {
    int w = RT_OPT.winW, h = RT_OPT.winH;
    if (win) SDL_GetWindowSize(win, &w, &h);
    int pw, ph;
    pixSize(&pw, &ph);
    int ow = pw, oh = ph;
    if (ren) SDL_GetRendererOutputSize(ren, &ow, &oh);
    double sx = w ? (double)ow / w : 1, sy = h ? (double)oh / h : 1, u = unitPx();
    *x = (ux * u + pw / 2.0) / sx;
    *y = (ph / 2.0 - uy * u) / sy;
    *k = u / sx;
}

static void toUnits(int x, int y, double *ux, double *uy) {
    int w = RT_OPT.winW, h = RT_OPT.winH;
    if (win) SDL_GetWindowSize(win, &w, &h);
    int pw, ph;
    pixSize(&pw, &ph);
    /* PageJaw 게임 칸: 창 픽셀 → 칸 안 */
    int ow = pw, oh = ph;
    if (PGV.w && ren && pg_on()) SDL_GetRendererOutputSize(ren, &ow, &oh), PGV.on = 1, pixSize(&pw, &ph);
    double sx = w ? (double)ow / w : 1, sy = h ? (double)oh / h : 1, u = unitPx(), X = x * sx, Y = y * sy;
    if (PGV.on) {
        X -= PGV.x;
        Y -= PGV.y;
        PGV.on = 0;
    }
    *ux = (X - pw / 2.0) / u;
    *uy = (ph / 2.0 - Y) / u;
}

void rd_to_units(int x, int y, double *ux, double *uy) { toUnits(x, y, ux, uy); } /* Emulator pick */

/* Emulator 편집 모드의 마우스 — 왼쪽: 손잡이를 끌면 옮기기 · 크기 · 돌리기 / 빈 곳을 누르면 고르기 (같은 것을 또
 *   누르면 한 단계 안쪽: 묶음 → 부분)
 *   오른쪽 끌기 = 자유 시점 돌리기 · 가운데 끌기 = 옮기기 · 휠 = 가까이 / 멀리 · Ctrl = 눈금 (15° · 0.1 배) */
static struct {
    int drag, axis, moved, lpick;
    double m0[2], last[2], p0[3], s0[3], r0[3], a0, c0[2];
} GD;

static int EMU_CAMAUTO, OVLPAUSED; /* 멈춘 동안 돌린 시점 (계속하면 게임 카메라로) · 오버레이가 멈춤 */

static double gzSeg(double px, double py, double x0, double y0, double x1, double y1) {
    double dx = x1 - x0, dy = y1 - y0, L = dx * dx + dy * dy, t = L > 1e-9 ? ((px - x0) * dx + (py - y0) * dy) / L : 0;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    double ex = x0 + t * dx - px, ey = y0 + t * dy - py;
    return sqrt(ex * ex + ey * ey);
}

static int gzHit(double px, double py) {
    if (!GZ.on) return -1;
    int best = -1;
    double bd = 9;
    for (int k = 0; k < 3; k++) {
        if (GZ.dim == 2 && (EMU_TOOL == 2 ? k != 2 : k == 2)) continue;
        if (EMU_TOOL == 2) {
            for (int i = 0; i < 32; i++)
                if (GZ.rok[k][i] && GZ.rok[k][i + 1]) {
                    double d =
                        gzSeg(px, py, GZ.ring[k][i][0], GZ.ring[k][i][1], GZ.ring[k][i + 1][0], GZ.ring[k][i + 1][1]);
                    if (d < bd) {
                        bd = d;
                        best = k;
                    }
                }
        } else {
            if (fabs(GZ.a[k][0] - GZ.o[0]) + fabs(GZ.a[k][1] - GZ.o[1]) < 4) continue;
            double d = gzSeg(px, py, GZ.o[0], GZ.o[1], GZ.a[k][0], GZ.a[k][1]);
            if (d < bd) {
                bd = d;
                best = k;
            }
        }
    }
    return best;
}

static void emuCamInit(void) {
    if (EMU_CAM_ON) return;
    EMU_CAM = CAM3;
    if (CAM3.zoom > 0 && CAM3.zoom != 1)
        for (int q = 0; q < 3; q++) EMU_CAM.eye[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;
    EMU_CAM.zoom = 1;
    EMU_CAM.roll = 0;
    EMU_CAM_ON = 1;
}

void rd_emu_gizmo(char *out, int cap) { /* 손잡이 (창 픽셀): "ok\t가운데 x y\t축 끝 x y ×3\t축 길이" · 없으면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH;
    if (win) SDL_GetWindowSize(win, &w, &h);
    int pw, ph;
    pixSize(&pw, &ph);
    double kx = pw ? (double)w / pw : 1, ky = ph ? (double)h / ph : 1;
    if (!GZ.on) {
        snprintf(out, cap, "ok");
        return;
    }
    int L = snprintf(out, cap, "ok\t%.0f %.0f", GZ.o[0] * kx, GZ.o[1] * ky);
    for (int k = 0; k < 3 && L < cap - 40; k++) {
        float x = GZ.a[k][0], y = GZ.a[k][1];
        if (EMU_TOOL == 2) {
            x = GZ.ring[k][4][0];
            y = GZ.ring[k][4][1];
        }
        L += snprintf(out + L, cap - L, "\t%.0f %.0f", x * kx, y * ky);
    }
    snprintf(out + L, cap - L, "\t%g", GZ.L); /* 축 길이 (세계 단위) */
}

/* 오버레이 닫기: 다중 선택 풀기 · 편집 모드는 플러그인 「편집」 그대로 · 오버레이가 멈췄으면 계속 */
static void emuOvlClose(void) {
    EMU_OVL = 0;
    EMU_NMSEL = 0;
    EMU_EDIT = EMU_EDITP;
    if (!EMU_EDITP) EMU_OUTLINE = NULL;
    EMU_SEQ++;
    if (OVLPAUSED) {
        OVLPAUSED = 0;
        emu_pause_set(0);
    }
}

/* 게임 화면 우클릭 = 그 모델을 오버레이로 (또 누르면 안쪽 부분) · 가운데 클릭 = 다중 선택에 넣거나 뺌 */
static void emuClick(int middle, double x, double y) {
    if (!emu_edit_ok() && !EMU_EDIT) return;
    char cmd[64], rep[1024];
    snprintf(cmd, sizeof cmd, "pick %d %d", (int)x, (int)y);
    gfx_emu_cmd(cmd, rep, sizeof rep);
    char *ids[16];
    int n = 0;
    for (char *q = strchr(rep, '\t'); q && n < 16; q = strchr(q, '\t')) {
        *q++ = 0;
        ids[n++] = q;
    }
    for (int i = 0; i < n; i++) {
        char *e = strchr(ids[i], '\t');
        if (e) *e = 0;
    }
    if (!n) {
        if (!middle && EMU_OVL) emuOvlClose();
        emu_dirty();
        return;
    } /* 빈 곳 우클릭 = 닫기 */
    if (middle && EMU_OVL && EMU_OUTLINE) {
        /* 고른 것 (또는 그 안) 은 그대로 */
        const char *top = ids[n - 1];
        for (int i = 0; i < n; i++)
            if (!strcmp(ids[i], EMU_OUTLINE)) return;
        snprintf(cmd, sizeof cmd, "msel+ %s", top);
        gfx_emu_cmd(cmd, rep, sizeof rep);
        emu_dirty();
        return;
    }
    int cur = -1;
    for (int i = 0; i < n; i++)
        if (EMU_OUTLINE && !strcmp(ids[i], EMU_OUTLINE)) cur = i;
    const char *pick = cur > 0    ? ids[cur - 1]
                       : cur == 0 ? ids[0]
                                  : ids[n - 1]; /* 처음 = 가장 바깥 묶음 · 또 누르면 안쪽 */
    for (int i = 0; i < EMU_NMSEL; i++)
        if (!strcmp(EMU_MSEL[i], pick)) {
            EMU_MSEL[i] = EMU_MSEL[--EMU_NMSEL];
            break;
        }
    snprintf(cmd, sizeof cmd, "sel %s", pick);
    gfx_emu_cmd(cmd, rep, sizeof rep);
    if (!EMU_OVL) {
        EMU_OVL = 1;
        EMU_EDIT = 1;
        if (!RT_PAUSE) {
            OVLPAUSED = 1;
            emu_pause_set(1);
        }
    }
    EMU_SEQ++;
    emu_dirty();
}

void rd_emu_ovl(char *out, int cap) { /* 오버레이 단추 가운데 (창 픽셀) 6 개 · 안 보이면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH;
    if (win) SDL_GetWindowSize(win, &w, &h);
    int pw, ph;
    pixSize(&pw, &ph);
    double kx = pw ? (double)w / pw : 1, ky = ph ? (double)h / ph : 1;
    int L = snprintf(out, cap, "ok");
    if (!EMU_OVL || !OVBOK) return;
    for (int i = 0; i < OVN && L < cap - 30; i++) {
        float x, y, s;
        ovlRect(i, &x, &y, &s);
        L += snprintf(out + L, cap - L, "\t%.0f %.0f", (x + s / 2) * kx, (y + s / 2) * ky);
    }
}

/* Terra 붓 — Emulator 편집 칸의 「지형 붓」: 켜면 왼쪽 끌기가 고르기 · 손잡이 대신 지형을 고침 (실행 중에만 · 코드는
 *   「저장」 이 그림 + 줄로)
 *   TBR_MODE 0 올리기 · 1 내리기 · 2 평평하게 (누른 곳 높이) · 3 부드럽게 · 4 칠하기 (겹 TBR_L · 0 부터) */
int TBR_ON, TBR_MODE, TBR_L;
double TBR_R = 4, TBR_S = 0.5;
static double TBR_Y;
static Terra *TBR_T;
static unsigned TBR_LAST;

/* 창 그림 픽셀 → 지난 프레임 카메라의 광선 → 가장 가까운 지형 점 */
static int terRay(double px, double py, Terra **out, double *hit) {
    if (!nTERS || C3f <= 0) return 0;
    double d[3];
    for (int q = 0; q < 3; q++) d[q] = C3F[q] + C3R[q] * (px - C3W / 2) / C3f + C3U[q] * (C3H / 2 - py) / C3f;
    norm3(d);
    double best = 1e300;
    int got = 0;
    for (int k = 0; k < nTERS; k++) {
        Terra *T = TERS[k];
        if (!T || !T->o || T->o->dead) continue;
        double lo[3] = {T->lo[0], T->lo[1] - 1e-6, T->lo[2]},
               hi[3] = {T->lo[0] + T->ext[0], T->lo[1] + T->ext[1] + 1e-6, T->lo[2] + T->ext[2]}, t0 = 0, t1 = 1e300;
        for (int a = 0; a < 3; a++) {
            if (fabs(d[a]) < 1e-12) {
                if (C3E[a] < lo[a] || C3E[a] > hi[a]) {
                    t0 = 1;
                    t1 = 0;
                }
                continue;
            }
            double u = (lo[a] - C3E[a]) / d[a], v = (hi[a] - C3E[a]) / d[a];
            if (u > v) {
                double x = u;
                u = v;
                v = x;
            }
            if (u > t0) t0 = u;
            if (v < t1) t1 = v;
        }
        if (t0 > t1 || t0 >= best) continue;
        double st = fmin(T->dx, T->dz) * 0.5, prev = t0;
        int n = (int)((t1 - t0) / st) + 2;
        if (n > 40000) {
            n = 40000;
            st = (t1 - t0) / (n - 2);
        }
        for (int i = 0; i <= n; i++) {
            double t = fmin(t0 + i * st, t1), y;
            double p[3] = {C3E[0] + d[0] * t, C3E[1] + d[1] * t, C3E[2] + d[2] * t};
            if (ter_at(T, p[0], p[2], &y, NULL) && p[1] <= y) { /* 넘어감 → 반으로 나눠 좁힘 */
                double a = prev, b = t;
                for (int r = 0; r < 24; r++) {
                    double m = (a + b) / 2, ym;
                    double q[3] = {C3E[0] + d[0] * m, C3E[1] + d[1] * m, C3E[2] + d[2] * m};
                    if (ter_at(T, q[0], q[2], &ym, NULL) && q[1] <= ym) b = m;
                    else a = m;
                }
                if (b < best) {
                    best = b;
                    *out = T;
                    for (int q = 0; q < 3; q++) hit[q] = C3E[q] + d[q] * b;
                    got = 1;
                }
                break;
            }
            prev = t;
            if (t >= t1) break;
        }
    }
    return got;
}

static int caveRayPx(double px, double py, double *hit, double *dir) { /* 창 픽셀 → 동굴 (지형 포함) 바위 첫 점 */
    if (!nCAVES || C3f <= 0) return 0;
    double d[3];
    for (int q = 0; q < 3; q++) d[q] = C3F[q] + C3R[q] * (px - C3W / 2) / C3f + C3U[q] * (C3H / 2 - py) / C3f;
    norm3(d);
    double best = 1e300, h[3];
    int got = 0;
    for (int k = 0; k < nCAVES; k++) {
        Cave *C = CAVES[k];
        if (C->solid ? 0 : !C->T || !C->T->o || C->T->o->dead) continue;
        if (cave_ray(C, C3E, d, 400, h)) {
            double e[3] = {h[0] - C3E[0], h[1] - C3E[1], h[2] - C3E[2]}, L = dot3(e, e);
            if (L < best) {
                best = L;
                memcpy(hit, h, sizeof h);
                got = 1;
            }
        }
    }
    if (dir) memcpy(dir, d, sizeof d);
    return got;
}

int rd_cave_hit(double x, double y, char *out, int cap) { /* (시험) 창 픽셀 → "ok\tx y z" · 없으면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH;
    if (win) SDL_GetWindowSize(win, &w, &h);
    int pw, ph;
    pixSize(&pw, &ph);
    double p[3];
    if (!caveRayPx(x * (w ? (double)pw / w : 1), y * (h ? (double)ph / h : 1), p, NULL)) {
        snprintf(out, cap, "ok");
        return 0;
    }
    snprintf(out, cap, "ok\t%.4g %.4g %.4g", p[0], p[1], p[2]);
    return 1;
}

static void terBrushAt(double px, double py, int first) {
    /* 동굴 파기 · 메우기 — 누른 바위 겉에 공 (메우기는 눈 쪽으로 반지름 절반 당김) · 0.06 초에 한 번 */
    if (TBR_MODE >= 5) {
        static unsigned last;
        unsigned now = SDL_GetTicks();
        if (!first && now - last < 60) return;
        last = now;
        double p[3], d[3];
        if (!caveRayPx(px, py, p, d)) return;
        extern void gfx_cave_brush(const double *p, double r, int fill);
        double r = TBR_R * (0.4 + 0.6 * TBR_S);
        if (TBR_MODE == 6)
            for (int q = 0; q < 3; q++) p[q] -= d[q] * r * 0.5;
        gfx_cave_brush(p, r, TBR_MODE == 6);
        EMU_SEQ++;
        emu_dirty();
        return;
    }
    Terra *T = NULL;
    double p[3];
    if (!terRay(px, py, &T, p)) return;
    if (first) {
        TBR_T = T;
        TBR_Y = p[1];
        TBR_LAST = 0;
    } else if (T != TBR_T) return;
    /* 세기 = 1 초에 (끌 때 · 움직임마다) */
    unsigned now = SDL_GetTicks();
    double dt = TBR_LAST ? fmin(0.1, (now - TBR_LAST) / 1000.0) : 1 / 30.0;
    TBR_LAST = now;
    double s = TBR_S * dt * 3;
    switch (TBR_MODE) {
        case 0:
        case 1: ter_raise(T, p[0], p[2], TBR_R, (TBR_MODE ? -1 : 1) * s * fmax(TBR_R * 0.25, T->ext[1] * 0.05)); break;
        case 2: ter_flatten(T, p[0], p[2], TBR_R, TBR_Y); break;
        case 3: ter_smooth(T, p[0], p[2], TBR_R, fmin(1, s * 2)); break;
        default:
            if (TBR_L >= 0 && TBR_L < 8 && T->L[TBR_L].img) ter_paint(T, TBR_L, p[0], p[2], TBR_R, fmin(1, s));
            break;
    }
    EMU_SEQ++;
    emu_dirty();
}

int rd_ter_hit(double x, double y, char *out, int cap) { /* (시험) 창 픽셀 → "ok\tid\tx y z" · 없으면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH;
    if (win) SDL_GetWindowSize(win, &w, &h);
    int pw, ph;
    pixSize(&pw, &ph);
    Terra *T = NULL;
    double p[3];
    if (!terRay(x * (w ? (double)pw / w : 1), y * (h ? (double)ph / h : 1), &T, p)) {
        snprintf(out, cap, "ok");
        return 0;
    }
    snprintf(out, cap, "ok\t%s\t%.4g %.4g %.4g", T->id, p[0], p[1], p[2]);
    return 1;
}

void rd_emu_mouse(int kind, double x, double y, int fromSdl) {
    (void)fromSdl;
    int w = RT_OPT.winW, h = RT_OPT.winH;
    if (win) SDL_GetWindowSize(win, &w, &h);
    int pw, ph;
    pixSize(&pw, &ph);
    double px = x * (w ? (double)pw / w : 1), py = y * (h ? (double)ph / h : 1);
#ifdef JB_WASM
    int snap = 0; /* 편집 모드는 Emulator (EXE 실행기) 만 */
#else
    int snap = (SDL_GetModState() & KMOD_CTRL) != 0;
#endif
    if (kind == 0) {
        {
            int t = ovlHit(px, py);
            if (t >= 0) {
                char rep[64]; /* 오버레이 단추 */
                if (t < 4) {
                    static const char *TN[4] = {"tool move", "tool scale", "tool rot", "tool pivot"};
                    gfx_emu_cmd(TN[t], rep, sizeof rep);
                } else if (t == 4) {
                    EMU_MLREQ++;
                    EMU_SEQ++;
                } else emuOvlClose();
                emu_dirty();
                return;
            }
        }
        {
            int t = gtmHit(px, py);
            if (t >= 0) {
                static const char *TN[4] = {"tool move", "tool scale", "tool rot", "tool pivot"};
                char rep[64];
                gfx_emu_cmd(TN[t], rep, sizeof rep);
                emu_dirty();
                return;
            }
        }
        if (TBR_ON && nTERS && gfx_oje()) {
            GD.drag = 6;
            GD.moved = 0;
            terBrushAt(px, py, 1);
            return;
        } /* 지형 붓 */
        int k = gzHit(px, py);
        double R[9];
        int gd = 0;
        if (k >= 0 && gfx_emu_pivot(GD.p0, R, GD.s0, GD.r0, &gd)) {
            GD.drag = 1;
            GD.axis = k;
            GD.m0[0] = px;
            GD.m0[1] = py;
            GD.a0 = atan2(-(py - GZ.o[1]), px - GZ.o[0]);
            return;
        }
        /* 카메라 벗어남: 왼쪽 끌기 = 돌리기 · 그냥 누르면 (편집 중) 고르기 */
        if (EMU_FREE && gfx_oje() && GD.lpick != 2) {
            GD.drag = 3;
            GD.lpick = 1;
            GD.moved = 0;
            GD.c0[0] = GD.last[0] = px;
            GD.c0[1] = GD.last[1] = py;
            return;
        }
        char cmd[64], rep[1024];
        snprintf(cmd, sizeof cmd, "pick %d %d", (int)x, (int)y);
        gfx_emu_cmd(cmd, rep, sizeof rep);
        char *ids[16];
        int n = 0;
        for (char *q = strchr(rep, '\t'); q && n < 16; q = strchr(q, '\t')) {
            *q++ = 0;
            ids[n++] = q;
        }
        for (int i = 0; i < n; i++) {
            char *e = strchr(ids[i], '\t');
            if (e) *e = 0;
        }
        const char *pick = NULL;
        /* 처음 = 가장 바깥 묶음 · 또 누르면 안쪽 */
        if (n) {
            int cur = -1;
            for (int i = 0; i < n; i++)
                if (EMU_OUTLINE && !strcmp(ids[i], EMU_OUTLINE)) cur = i;
            pick = cur > 0 ? ids[cur - 1] : cur == 0 ? ids[0] : ids[n - 1];
        }
        snprintf(cmd, sizeof cmd, "sel %s", pick ? pick : "");
        gfx_emu_cmd(cmd, rep, sizeof rep);
        emu_dirty();
        return;
    }
    /* 움직이지 않고 뗌 = 누름 (우클릭 · 가운데 클릭) */
    if (kind == 4 || kind == 6) {
        int click = GD.drag == kind - 1 && !GD.moved;
        GD.drag = 0;
        if (click) emuClick(kind == 6, x, y);
        return;
    }
    if (kind == 2) {
        int click = GD.lpick && GD.drag == 3 && !GD.moved;
        GD.drag = 0;
        GD.lpick = 0;
        if (click && EMU_EDIT) {
            GD.lpick = 2;
            rd_emu_mouse(0, x, y, 0);
            GD.drag = 0;
            GD.lpick = 0;
        }
        return;
    }
    /* 시점은 끌기 시작할 때 (누르기만 하면 그대로) */
    if (kind == 3 || kind == 5) {
        GD.drag = kind;
        GD.moved = 0;
        GD.c0[0] = GD.last[0] = px;
        GD.last[1] = GD.c0[1] = py;
        return;
    }
    if (kind == 7) {
        if (!gfx_oje() || !(EMU_EDIT || RT_PAUSE || EMU_FREE)) return;
        if (!EMU_CAM_ON && !EMU_EDIT) EMU_CAMAUTO = 1;
        emuCamInit();
        double f = pow(0.88, x);
        for (int q = 0; q < 3; q++) EMU_CAM.eye[q] = EMU_CAM.at[q] + (EMU_CAM.eye[q] - EMU_CAM.at[q]) * f;
        EMU_SEQ++;
        emu_dirty();
        return;
    }
    if (kind != 1 || !GD.drag) return;
    if (GD.drag == 6) {
        terBrushAt(px, py, 0);
        return;
    }
    if (GD.drag == 3 || GD.drag == 5) { /* 자유 시점 */
        /* 실행 중 (편집 아님) 에는 게임 카메라 그대로 */
        if (!GD.moved) {
            if (fabs(px - GD.c0[0]) + fabs(py - GD.c0[1]) < 5) return;
            if (!gfx_oje() || !(EMU_EDIT || RT_PAUSE || EMU_FREE)) {
                GD.drag = 0;
                return;
            }
            GD.moved = 1;
            if (!EMU_CAM_ON && !EMU_EDIT) EMU_CAMAUTO = 1;
            emuCamInit();
        }
        double dx = px - GD.last[0], dy = py - GD.last[1];
        GD.last[0] = px;
        GD.last[1] = py;
        double v[3] = {EMU_CAM.eye[0] - EMU_CAM.at[0], EMU_CAM.eye[1] - EMU_CAM.at[1], EMU_CAM.eye[2] - EMU_CAM.at[2]},
               r = sqrt(dot3(v, v));
        if (r < 1e-9) r = 1e-9;
        if (GD.drag == 3) {
            double yaw = atan2(v[0], v[2]) - dx * 0.006, pit = asin(fmax(-1, fmin(1, v[1] / r))) + dy * 0.006;
            if (pit > 1.53) pit = 1.53;
            if (pit < -1.53) pit = -1.53;
            EMU_CAM.eye[0] = EMU_CAM.at[0] + r * cos(pit) * sin(yaw);
            EMU_CAM.eye[1] = EMU_CAM.at[1] + r * sin(pit);
            EMU_CAM.eye[2] = EMU_CAM.at[2] + r * cos(pit) * cos(yaw);
        } else {
            double f[3] = {-v[0] / r, -v[1] / r, -v[2] / r}, up[3] = {0, 1, 0}, rt[3], u[3];
            cross3(f, up, rt);
            norm3(rt);
            cross3(rt, f, u);
            double k = r * 0.0016;
            for (int q = 0; q < 3; q++) {
                double m = (-dx * rt[q] + dy * u[q]) * k;
                EMU_CAM.eye[q] += m;
                EMU_CAM.at[q] += m;
            }
        }
        EMU_SEQ++;
        emu_dirty();
        return;
    }
    /* 손잡이 끌기 — 시작 값에서 마우스가 축을 따라 간 만큼 */
    int k = GD.axis;
    char cmd[200], rep[256];
    double v[3];
    const char *what;
    const char *id = EMU_OUTLINE;
    if (!id) {
        GD.drag = 0;
        return;
    }
    if (EMU_TOOL == 2) {
        double a = atan2(-(py - GZ.o[1]), px - GZ.o[0]), d = (a - GD.a0) / D2R;
        while (d > 180) d -= 360;
        while (d < -180) d += 360;
        /* 축이 이쪽을 보면 화면에서 시계 반대 = + */
        double toward = GZ.dim == 2 ? 1 : -dot3(GZ.ax[k], C3F) >= 0 ? 1 : -1;
        d *= toward;
        memcpy(v, GD.r0, sizeof v);
        v[k] += d;
        if (snap) v[k] = round(v[k] / 15) * 15;
        what = "rot";
    } else {
        double Ax = GZ.a[k][0] - GZ.o[0], Ay = GZ.a[k][1] - GZ.o[1], L2 = Ax * Ax + Ay * Ay;
        if (L2 < 1) return;
        double t = ((px - GD.m0[0]) * Ax + (py - GD.m0[1]) * Ay) / L2; /* 축 길이 (화면) 의 몇 배 */
        if (EMU_TOOL == 0 || EMU_TOOL == 3) {
            memcpy(v, GD.p0, sizeof v);
            double dw = t * GZ.L;
            for (int q = 0; q < 3; q++) v[q] += GZ.ax[k][q] * dw;
            if (snap) v[k] = round(v[k] * (EMU_TOOL == 3 ? 10 : 2)) / (EMU_TOOL == 3 ? 10 : 2);
            what = EMU_TOOL == 3 ? "cm" : "pos";
        } else {
            memcpy(v, GD.s0, sizeof v);
            double f = 1 + t;
            if (snap) f = round(f * 10) / 10;
            if (f < 0.02) f = 0.02;
            v[k] = GD.s0[k] * f;
            what = "scale";
        }
    }
    snprintf(cmd, sizeof cmd, "set %s %s %.6g %.6g %.6g", id, what, v[0], v[1], v[2]);
    gfx_emu_cmd(cmd, rep, sizeof rep);
    EMU_SEQ++;
    emu_dirty();
}
