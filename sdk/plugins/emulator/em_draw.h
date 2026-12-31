/* em_draw.h — 탭 그리기 · 묻는 창 · 키
 * emulator.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void mlPoll(void) { /* 오버레이의 ModelList 단추 (실행기의 요청 횟수가 늘면) */
    char r[512];
    if (!ctlCmd("state", r, sizeof r)) return;
    char *f[12];
    int n = 0;
    for (char *q = r; q && n < 12;) {
        f[n++] = q;
        q = strchr(q, '\t');
        if (q) *q++ = 0;
    }
    if (n < 8) return;
    int k = atoi(f[7]);
    if (MLSEEN < 0) {
        MLSEEN = k;
        return;
    }
    if (k != MLSEEN) {
        MLSEEN = k;
        if (f[3][0]) mlOpen(f[3], 1);
    }
}

/* ---- 탭 그리기 · 입력 ---- */
static int HDRH(void) { return FULL ? 0 : S(EXPON ? 86 : 52); }

static const char *BTK[NBTN] = {"BTN_RESHOOT", "BTN_PTSAVE", "BTN_PTLOAD", "BTN_MACRO",  "PAUSE",
                                "BTN_SPEED1",  "BTN_EDIT",   "BTN_FULL",   "BTN_CAMFREE"};

static const char *btLabel(int i, char *buf, int n) {
    switch (i) {
        case 4: return live() && CT->pause ? T("RESUME") : T("PAUSE");
        case 5: spdLabel(buf, n); return buf;
        case 6: return EDIT ? T("ED_DONE") : T("BTN_EDIT");
        case 7: return FULL ? T("BTN_UNFULL") : T("BTN_FULL");
        case 8: return FREEC ? T("BTN_CAMFIT") : T("BTN_CAMFREE");
        default: return T(BTK[i]);
    }
}

static char LBL[200][64]; /* 단추 id → 보이는 글 (emulator_ui "click …" 가 글로 찾음) */

static void tbtn(JdhCanvas *cv, int x, int y, int w, int h, int id, const char *label, int enabled, int on) {
    if (id > 0 && id < 200) snprintf(LBL[id], sizeof LBL[id], "%s", label);
    btn(cv, &HTAB, x, y, w, h, id, label, enabled, on);
}

static void btnTab(JdhCanvas *cv, int x, int y, int w, int h, int id, const char *label, int enabled, int on) {
    if (BT_Y0 >= 0 && (y < BT_Y0 || y + h > BT_Y1)) return;
    tbtn(cv, x, y, w, h, id, label, enabled, on);
}

/* 1 = 아직 찍은 적 없음 · 2 = 저장돼서 옛 그림 ·  시작 · 프로젝트 열 때: 탭을 실제로 볼 때 처음 찍음 (보지 않으면
 * 게임을 띄우지도 · 그림을 들고 있지도 않음) */
static int WANTSHOT;

static int reshotTick(void) {
    if (!RUNNING && !H->running()) capture();
    return 0;
}

static void drawEdit(JdhCanvas *cv, int w, int h) { /* 오른쪽 칸 (편집 중일 때만) */
    HitTab *t = &HTAB;
    int x = w - S(PW) - S(8), y = HDRH(), cw = S(PW) - S(4);
    (void)h;
    H->cvFill(cv, x - S(4), y - S(4), cw + S(12), h - y, C(JDH_C_BG));
    {
        int sh = LH * 3 + S(4);
        if (sh < S(58)) sh = S(58);
        wrapText(cv, x, y, cw, y + sh, SELLAB, C(JDH_C_ACCENT), JDH_F_UI);
        y += sh;
    }
    check(cv, t, x, y, cw, S(22), W_PCD, T("ED_PCD"), PCDON);
    y += S(26);
    static const char *K[4] = {"ED_T_MOVE", "ED_T_ROT", "ED_T_SCALE", "ED_T_PIVOT"};
    for (int k = 0; k < 4; k++) {
        char b[80];
        snprintf(b, sizeof b, k == TOOLCUR ? "● %s" : "%s", T(K[k]));
        tbtn(cv, x + k * (cw / 4), y, cw / 4 - S(4), S(26), W_TOOL + k, b, 1, k == TOOLCUR);
    }
    y += S(32);
    static const char *RL[4] = {"ED_POS", "ED_ROT", "ED_SCALE", "ED_PIVOT"};
    int pc = PCDON && !strcmp(SELKIND, "2d");
    for (int r = 0; r < 4; r++) {
        textIn(cv, x, y, S(46), S(24), T(r == 0 && pc ? "ED_PCDPOS" : RL[r]), C(JDH_C_TEXT), JDH_F_UI, 0);
        for (int k = 0; k < 3; k++) {
            int fw = (cw - S(48)) / 3;
            field(cv, t, x + S(48) + k * fw, y, fw - S(4), S(24), W_EE + r * 3 + k, EE[r * 3 + k],
                  SEL[0] && !(r == 3 && EEDIS[k]));
        }
        y += S(28);
    }
    tbtn(cv, x + cw - S(90), y, S(86), S(26), W_APPLY, T("ED_APPLY"), SEL[0] != 0, 0);
    y += S(32);
    tbtn(cv, x, y, cw / 2 - S(4), S(26), W_GOTO, T("ED_GOTO"), SEL[0] != 0, 0);
    tbtn(cv, x + cw / 2, y, cw / 2 - S(4), S(26), W_COPY, T("ED_COPY"), SEL[0] != 0, 0);
    tbtn(cv, x, y + S(30), cw / 2 - S(4), S(26), W_PATCH, T("ED_PATCH"), SEL[0] != 0, 0);
    tbtn(cv, x + cw / 2, y + S(30), cw / 2 - S(4), S(26), W_ML, "ModelList", SEL[0] != 0, 0);
    y += S(68);
    check(cv, t, x, y, cw - S(100), S(24), W_CAM, T("ED_CAM"), CAMON);
    tbtn(cv, x + cw - S(96), y, S(92), S(24), W_CAMOFF, T("ED_CAMOFF"), 1, 0);
    y += S(30);
    static const char *CL[5] = {"ED_YAW", "ED_PITCH", "ED_DIST", "ED_FOV", "ED_AT"};
    for (int k = 0; k < 4; k++) {
        textIn(cv, x, y, S(60), S(26), T(CL[k]), C(JDH_C_TEXT), JDH_F_UI, 0);
        slider(cv, t, x + S(60), y, cw - S(64), S(26), W_ETB + k, &ETB[k], NULL, 0);
        y += S(30);
    }
    textIn(cv, x, y, S(60), S(24), T(CL[4]), C(JDH_C_TEXT), JDH_F_UI, 0);
    for (int k = 0; k < 3; k++) {
        int fw = (cw - S(60)) / 3;
        field(cv, t, x + S(60) + k * fw, y, fw - S(4), S(24), W_ET + k, ETX[k], 1);
    }
    y += S(36);
    static const char *TM[7] = {"ED_TBR_RAISE", "ED_TBR_LOWER", "ED_TBR_FLAT", "ED_TBR_SMOOTH",
                                "ED_TBR_PAINT", "ED_TBR_CCUT",  "ED_TBR_CFILL"};
    check(cv, t, x, y, cw / 2 - S(4), S(24), W_TBR, T("ED_TBR"), TBRON);
    {
        char b[120];
        snprintf(b, sizeof b, "%s  ▾", T(TM[TBRM >= 0 && TBRM < 7 ? TBRM : 0]));
        field(cv, t, x + cw / 2, y, cw / 2 - S(4), S(24), W_TBRM, b, 1);
    }
    y += S(30);
    static const char *TL[3] = {"ED_TBR_R", "ED_TBR_S", "ED_TBR_L"};
    for (int k = 0; k < 3; k++) {
        int cx = x + k * (cw / 3);
        textIn(cv, cx, y, S(44), S(24), T(TL[k]), C(JDH_C_TEXT), JDH_F_UI, 0);
        field(cv, t, cx + S(44), y, cw / 3 - S(48), S(24), W_TBRE + k, TBRE[k], 1);
    }
    y += S(30);
    tbtn(cv, x + cw / 2, y, cw / 2 - S(4), S(26), W_TBRSAVE, T("ED_TBRSAVE"), 1, 0);
}

static void drawTab(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud;
    HitTab *t = &HTAB;
    t->n = 0;
    LH = H->cvLineH(cv, JDH_F_UI);
    int lw = LASTW, lh = LASTH;
    LASTW = w;
    LASTH = h;
    if (WANTSHOT && !BUSY) {
        int old = WANTSHOT == 2;
        WANTSHOT = 0;
        if ((!SHOT || old) && !RUNNING) {
            if (old) tmSet(TM_RESHOT, 300, reshotTick);
            else capture();
        }
    }
    H->cvFill(cv, 0, 0, w, h, C(JDH_C_BG));
    if (FULL) { /* 전체화면: 게임 화면만 (머리 · 여백 없음) */
        H->cvFill(cv, 0, 0, w, h, 0);
        if (RUNNING) {
            int nw, nh;
            resFit(w, h, &nw, &nh);
            int nx = (w - nw) / 2, ny = (h - nh) / 2;
            natPlace(NATSHOWN, nx, ny, nw, nh);
            if (!NATSHOWN) wrapText(cv, S(24), S(24), w - S(48), h, T("RUN_HINT"), C(JDH_C_DIM), JDH_F_UI);
        } else {
            natPlace(0, 0, 0, 0, 0);
            if (SHOT) {
                double k = (double)w / SW;
                if ((double)h / SH < k) k = (double)h / SH;
                int dw = (int)(SW * k), dh = (int)(SH * k);
                H->cvImage(cv, (w - dw) / 2, (h - dh) / 2, dw, dh, SHOT, SW, SH);
            }
            wrapText(cv, S(24), S(24), w - S(48), S(80), T("FULL_HINT"), C(JDH_C_DIM), JDH_F_UI);
        }
        return;
    }
    /* 머리 단추 (오른쪽부터: 다시 찍기 · 지점 불러오기 · 지점 저장 · 매크로 생성 · 일시 정지 · 배속 · 전체화면 · 편집) */
    static const int ord[8] = {0, 2, 1, 3, 4, 5, 7, 6};
    int bw[NBTN], need = 0;
    char sb[NBTN][64];
    const char *lab[NBTN];
    for (int i = 0; i < NBTN; i++) {
        lab[i] = btLabel(i, sb[i], sizeof sb[i]);
        bw[i] = S(i == 2 ? 108 : 92);
        int tw = H->cvTextW(cv, lab[i], JDH_F_UI) + S(20);
        if (tw > bw[i]) bw[i] = tw;
    }
    for (int j = 0; j < 8; j++) {
        int k = ord[j];
        if (k == 6 && !EXPON) continue;
        need += bw[k] + S(6);
    }
    /* 좁으면 단추를 줄여 머리 글이 잘리지 않게 */
    double sc = 1;
    int room = w - S(12) - S(140);
    if (need > room && need > 0) {
        sc = (double)room / need;
        if (sc < 0.7) sc = 0.7;
    }
    int x = w - S(12);
    for (int j = 0; j < 8; j++) {
        int k = ord[j];
        if (k == 6 && !EXPON) continue;
        int b = (int)(bw[k] * sc);
        x -= b;
        tbtn(cv, x, S(10), b, S(30), W_BT + k, lab[k], k == 0 ? !BUSY : 1,
             (k == 3 && MACON) || (k == 4 && live() && CT->pause) || (k == 6 && EDIT) || (k == 7 && FULL));
        x -= S(6);
    }
    int btnl = x;
    textIn(cv, S(12), S(10), S(116), S(30), T("TAB"), C(JDH_C_TEXT), JDH_F_BOLD, 0);
    if (btnl - S(8) > S(130))
        textIn(cv, S(130), S(10), btnl - S(8) - S(130), S(30), WHEN, RUNNING ? C(JDH_C_ACCENT) : C(JDH_C_DIM), JDH_F_UI,
               0);
    if (EXPON) { /* 둘째 줄: 시점 슬라이더 · 초 칸 · 끝 시각 · 카메라 벗어나기 (전체화면은 0.10.2 부터 첫 줄) */
        int y = S(50), cfw = (int)fmax(S(120), H->cvTextW(cv, lab[8], JDH_F_UI) + S(20));
        tbtn(cv, w - S(12) - cfw, y, cfw, S(28), W_BT + 8, lab[8], 1, FREEC);
        int right = w - S(12) - cfw - S(8);
        textIn(cv, S(12), y, S(58), S(28), T("TS_LABEL"), C(JDH_C_DIM), JDH_F_UI, 0);
        int tw = right - S(72) - S(6) - S(76) - S(6) - S(110);
        if (tw < S(60)) tw = S(60);
        {
            double tk[64];
            for (int i = 0; i < NMT; i++) tk[i] = MTICK[i] / 100;
            slider(cv, t, S(72), y, tw, S(28), W_TSL, &TSL, tk, NMT);
        }
        field(cv, t, S(72) + tw + S(6), y + S(2), S(76), S(24), W_TSEC, TSECT, TSL.on);
        textIn(cv, S(72) + tw + S(6) + S(80), y, S(110), S(28), TTOT, C(JDH_C_DIM), JDH_F_UI, 0);
    }
    int mw = MACON ? S(MWV) : 0, hy = HDRH(), ax = S(12) + (mw ? mw + S(12) : 0),
        aw = w - S(24) - (EDIT ? S(PW) + S(8) : 0) - (mw ? mw + S(12) : 0), ah = h - hy - S(12);
    if (aw < 10) aw = 10;
    if (ah < 10) ah = 10;
    if (mw) { /* 매크로 칸 | 실행 · 코드 칸 경계 (끌어서 너비 바꿈) */
        int gx = S(12) + mw, on = HTAB.hov == W_MSPL || HTAB.down == W_MSPL;
        H->cvFill(cv, gx + S(5), hy, S(2), ah, on ? C(JDH_C_ACCENT) : C(JDH_C_DIM));
        for (int k = -1; k <= 1; k++)
            H->cvFill(cv, gx + S(4), hy + ah / 2 + k * S(6) - S(1), S(4), S(2), on ? C(JDH_C_ACCENT) : C(JDH_C_DIM));
        hitAdd(&HTAB, gx, hy, S(12), ah, W_MSPL);
    }
    if (RUNNING) {
        /* 정한 비율 · 해상도 (가운데 · 남는 곳은 여백) */
        int nw, nh;
        resFit(aw, ah, &nw, &nh);
        int nx = ax + (aw - nw) / 2, ny = hy + (ah - nh) / 2;
        natPlace(NATSHOWN, nx, ny, nw, nh);
        if (!NATSHOWN) wrapText(cv, ax, hy, aw, hy + ah, T("RUN_HINT"), C(JDH_C_DIM), JDH_F_UI);
    } else {
        natPlace(0, 0, 0, 0, 0);
        if (SHOT && !MSGT[0]) {
            double k = (double)aw / SW;
            if ((double)ah / SH < k) k = (double)ah / SH;
            if (RESW > 0 && RESH > 0 && k > 1) k = 1;
            int dw = (int)(SW * k), dh = (int)(SH * k), dx = ax + (aw - dw) / 2, dy = hy + (ah - dh) / 2;
            H->cvImage(cv, dx, dy, dw, dh, SHOT, SW, SH);
            H->cvFrame(cv, dx - 1, dy - 1, dw + 2, dh + 2, C(JDH_C_LINE));
        } else
            wrapText(cv, ax, hy, aw, hy + ah, MSGT[0] ? MSGT : T("PRESS_RESHOOT"),
                     strstr(MSGT, "\xE2\x9C\x96") ? C(JDH_C_ERROR) : C(JDH_C_DIM), JDH_F_UI);
        /* 탭 크기가 바뀌면 그 크기로 다시 찍음 */
        if (SHOT && !BUSY && !(RESW > 0 && RESH > 0) && (w != lw || h != lh)) {
            int ww = w - S(24), hh = h - hy - S(12);
            resFit(ww, hh, &ww, &hh);
            if (ww >= 160 && hh >= 120 && (abs(ww - SW) > 40 || abs(hh - SH) > 40)) tmSet(TM_RESHOT, 700, reshotTick);
        }
    }
    if (mw) drawMacSide(cv, S(12), hy, mw, ah);
    if (EDIT) drawEdit(cv, w, h);
}

static char *fieldBuf(int id, int *cap) {
    if (id >= W_EE && id < W_EE + 12) {
        *cap = 40;
        return EE[id - W_EE];
    }
    if (id >= W_ET && id < W_ET + 3) {
        *cap = 40;
        return ETX[id - W_ET];
    }
    if (id >= W_TBRE && id < W_TBRE + 3) {
        *cap = 16;
        return TBRE[id - W_TBRE];
    }
    if (id == W_TSEC) {
        *cap = 32;
        return TSECT;
    }
    return NULL;
}

static void askDone(const char *txt, void *ud) {
    int id = (int)(intptr_t)ud;
    ASKF = 0;
    if (!txt) {
        redraw();
        return;
    }
    int cap = 0;
    char *b = fieldBuf(id, &cap);
    if (b) snprintf(b, (size_t)cap, "%s", txt);
    if (id >= W_EE && id < W_EE + 12) edApply();
    else if (id >= W_ET && id < W_ET + 3) edCamSend();
    else if (id >= W_TBRE && id < W_TBRE + 3) tbrSend();
    else if (id == W_TSEC) {
        char *e;
        double v = strtod(txt, &e);
        if (e != txt) seekTo((int)(v * 1000 + 0.5));
        else H->uStatus(T("ED_BADNUM"));
    }
    redraw();
}

static void askField(int id) {
    char title[160] = "";
    static const char *AX[3] = {"X", "Y", "Z"};
    if (id >= W_EE && id < W_EE + 12) {
        static const char *RL[4] = {"ED_POS", "ED_ROT", "ED_SCALE", "ED_PIVOT"};
        int r = (id - W_EE) / 3;
        snprintf(title, sizeof title, "%s %s · %s", T(r == 0 && PCDON && !strcmp(SELKIND, "2d") ? "ED_PCDPOS" : RL[r]),
                 AX[(id - W_EE) % 3], SEL);
    } else if (id >= W_ET && id < W_ET + 3) snprintf(title, sizeof title, "%s %s", T("ED_AT"), AX[id - W_ET]);
    else if (id >= W_TBRE && id < W_TBRE + 3) {
        static const char *TL[3] = {"ED_TBR_R", "ED_TBR_S", "ED_TBR_L"};
        snprintf(title, sizeof title, "%s · %s", T("ED_TBR"), T(TL[id - W_TBRE]));
    } else if (id == W_TSEC) snprintf(title, sizeof title, "%s (s)", T("TS_LABEL"));
    int cap = 0;
    char *b = fieldBuf(id, &cap);
    if (!b) return;
    ASKF = id;
    H->uAsk(title, b, askDone, (void *)(intptr_t)id);
}

static void tbrmPick(int i, void *ud) {
    (void)ud;
    if (i >= 0 && i < 7) {
        TBRM = i;
        tbrSend();
        redraw();
    }
}

static void tabAct(int k) { /* 누른 것 (마우스 · emulator_ui "click …") */
    char r[64];
    if (macAct(k)) {
        redraw();
        return;
    }
    if (k >= W_BT && k < W_BT + NBTN) {
        switch (k - W_BT) {
            case 0: capture(); break;
            case 1:
                if (projRoot()) savePoint();
                break;
            case 2: pointMenu(); break;
            case 3:
                if (!projRoot()) H->uStatus(T("OPEN_PROJECT"));
                else {
                    MACON = !MACON;
                    MPS = 0;
                    if (MACON) macShow(MSEL);
                }
                break;
            case 4: togglePause(); break;
            case 5: speedMenu(); break;
            case 6: edToggle(); break;
            case 7: fullToggle(); break;
            case 8: freeToggle(); break;
        }
    } else if (k >= W_TOOL && k < W_TOOL + 4) {
        static const char *TC[4] = {"tool move", "tool rot", "tool scale", "tool pivot"};
        ctlCmd(TC[k - W_TOOL], r, sizeof r);
        edTools();
    } else if ((k >= W_EE && k < W_EE + 12) || (k >= W_ET && k < W_ET + 3) || (k >= W_TBRE && k < W_TBRE + 3) ||
               k == W_TSEC)
        askField(k);
    else if (k == W_APPLY) edApply();
    else if (k == W_GOTO) edGoto();
    else if (k == W_COPY) edCopy();
    else if (k == W_PATCH) edPatch();
    else if (k == W_ML) edModelList();
    else if (k == W_PCD) {
        PCDON = !PCDON;
        if (PCDON && SEL[0] && !strcmp(SELKIND, "2d") && !pcdNow()) H->uStatus(T("ED_PCDNONE"));
        edRefresh(1);
    } else if (k == W_CAM) {
        if (!CAMON) {
            CAMON = 1;
            edCamSend();
        } else {
            ctlCmd("cam off", r, sizeof r);
            edRefresh(1);
        }
    } else if (k == W_CAMOFF) {
        ctlCmd("cam off", r, sizeof r);
        FREEC = 0;
        edRefresh(1);
    } else if (k == W_TBR) {
        TBRON = !TBRON;
        tbrSend();
    } else if (k == W_TBRM) {
        static const char *TM[7] = {"ED_TBR_RAISE", "ED_TBR_LOWER", "ED_TBR_FLAT", "ED_TBR_SMOOTH",
                                    "ED_TBR_PAINT", "ED_TBR_CCUT",  "ED_TBR_CFILL"};
        char m[600];
        size_t n = 0;
        for (int i = 0; i < 7; i++)
            n += (size_t)snprintf(m + n, sizeof m - n, "%s%s%s", i == TBRM ? "✓ " : "", T(TM[i]), i < 6 ? "\n" : "");
        H->uMenu(m, tbrmPick, NULL);
    } else if (k == W_TBRSAVE) tbrSave();
    redraw();
}

static int keyCommon(const JdhInput *in) { /* Alt+Space = 일시 정지 · F11 = 전체화면 · Esc = 전체화면 끝 */
    int sp =
        (in->kind == JDH_IN_KEY && in->key == ' ') || (in->kind == JDH_IN_CHAR && in->text && !strcmp(in->text, " "));
    if (sp && (in->mods & JDH_MOD_ALT) && live()) {
        togglePause();
        return 1 | JDH_EAT;
    }
    int rk = (in->kind == JDH_IN_KEY && (in->key == 'r' || in->key == 'R')) ||
             (in->kind == JDH_IN_CHAR && in->text && (!strcmp(in->text, "r") || !strcmp(in->text, "R")));
    /* Alt+R = 녹화 시작 / 끝 */
    if (rk && (in->mods & JDH_MOD_ALT) && live()) {
        macRec(MRECING >= 0 ? MRECING : MSEL);
        return 1 | JDH_EAT;
    }
    if (in->kind != JDH_IN_KEY) return 0;
    if (FULL && in->key == JDH_K_ESC) {
        fullToggle();
        return 1;
    }
    if (in->key == JDH_K_F1 + 10) {
        fullToggle();
        return 1;
    }
    return 0;
}

static int inTab(const JdhInput *in, void *ud) {
    (void)ud;
    HitTab *t = &HTAB;
    if (in->kind == JDH_IN_MOVE) {
        if (t->down == W_MSPL) {
            int nw = (in->x - MSPX) * 100 / (S(100) > 0 ? S(100) : 100);
            if (nw < 160) nw = 160;
            if (nw > 640) nw = 640;
            if (nw != MWV) {
                MWV = nw;
                redraw();
            }
            return 1;
        }
        if (t->down == W_TSL) {
            const Hit *h = hitOf(t, W_TSL);
            if (h) {
                TSL.pos = slPos(h, &TSL, in->x);
                TDRAG = 1;
                snprintf(TSECT, sizeof TSECT, "%.1f", TSL.pos / 10.0);
            }
            return 1;
        }
        if (t->down >= W_ETB && t->down < W_ETB + 4) {
            const Hit *h = hitOf(t, t->down);
            if (h) ETB[t->down - W_ETB].pos = slPos(h, &ETB[t->down - W_ETB], in->x);
            return 1;
        }
        int k = hitAt(t, in->x, in->y);
        if (k != t->hov) {
            t->hov = k;
            return 1;
        }
        return 0;
    }
    if (in->kind == JDH_IN_LEAVE) {
        t->hov = 0;
        return 1;
    }
    if (in->kind == JDH_IN_WHEEL) {
        int k = hitAt(t, in->x, in->y);
        if (k >= W_MX && k <= W_MPANE) {
            MPS -= in->wheel * S(40);
            if (MPS > MPSMAX) MPS = MPSMAX;
            if (MPS < 0) MPS = 0;
            redraw();
            return 1;
        }
        return 0;
    }
    if (in->kind == JDH_IN_DOWN && in->button == 1) {
        int k = hitAt(t, in->x, in->y);
        t->down = k;
        if (!k) return 0;
        if (k == W_MSPL) {
            MSPX = in->x - S(MWV);
            redraw();
            return 1;
        }
        if (k == W_TSL) {
            const Hit *h = hitOf(t, k);
            if (h) {
                TSL.pos = slPos(h, &TSL, in->x);
                TDRAG = 1;
                snprintf(TSECT, sizeof TSECT, "%.1f", TSL.pos / 10.0);
            }
            return 1;
        }
        if (k >= W_ETB && k < W_ETB + 4) {
            const Hit *h = hitOf(t, k);
            if (h) ETB[k - W_ETB].pos = slPos(h, &ETB[k - W_ETB], in->x);
            return 1;
        }
        t->down = 0;
        tabAct(k);
        return 1;
    }
    if (in->kind == JDH_IN_UP) {
        int d = t->down;
        t->down = 0;
        if (d == W_MSPL) {
            redraw();
            return 1;
        }
        if (d == W_TSL) {
            TDRAG = 0;
            if (live() && abs(TSL.pos * 100 - (int)CT->vt) >= 100) seekTo(TSL.pos * 100);
            return 1;
        }
        if (d >= W_ETB && d < W_ETB + 4) {
            edCamSend();
            return 1;
        }
        return 0;
    }
    if (in->kind == JDH_IN_KEY || in->kind == JDH_IN_CHAR) return keyCommon(in);
    return 0;
}
