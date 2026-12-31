/* em_seek.h — 시점 옮기기 · 자유 시점 · 전체화면
 * emulator.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

typedef int (*MlOpenFn)(const char *, const wchar_t *);
typedef int (*MlOnlyFn)(int);

/* 고른 3D 오브젝트 · 묶음을 ModelList 플러그인으로 (그 플러그인의 modellist_open) */
static void mlOpen(const char *id, int only) {
    void *m = H->uPlugin ? H->uPlugin("modellist") : NULL;
    MlOpenFn fn = m && H->uSym ? (MlOpenFn)H->uSym(m, "modellist_open") : NULL;
    MlOnlyFn on = m && H->uSym ? (MlOnlyFn)H->uSym(m, "modellist_only") : NULL;
    if (!fn) {
        H->uStatus(T("ED_NOML"));
        return;
    }
    static char *buf;
    if (!buf && !(buf = malloc(32768))) return;
    char c[200];
    snprintf(c, sizeof c, "model %s", id);
    if (!ctlCmd(c, buf, 32768)) {
        H->uStatus(T("NOT_RUNNING"));
        return;
    }
    if (!strncmp(buf, "err ", 4)) {
        H->uStatus(buf + 4);
        return;
    }
    /* UTF-8 → wchar_t (Windows UTF-16 · 그 밖 UTF-32) */
    wchar_t wid[128];
    size_t i = 0;
    for (const unsigned char *q = (const unsigned char *)id; *q && i < 120;) {
        unsigned cp = *q++;
        int more = cp >= 0xF0 ? 3 : cp >= 0xE0 ? 2 : cp >= 0xC0 ? 1 : 0;
        cp &= more == 3 ? 7 : more == 2 ? 15 : more == 1 ? 31 : 127;
        while (more-- && *q) cp = cp << 6 | (*q++ & 63);
        if (sizeof(wchar_t) == 2 && cp > 0xFFFF) {
            cp -= 0x10000;
            wid[i++] = (wchar_t)(0xD800 + (cp >> 10));
            wid[i++] = (wchar_t)(0xDC00 + (cp & 1023));
        } else wid[i++] = (wchar_t)cp;
    }
    wid[i] = 0;
    if (!fn(buf, wid)) H->uStatus(T("ED_NOML"));
    else if (only && on) on(1);
}

static void edModelList(void) {
    if (!SEL[0]) {
        H->uStatus(T("ED_NOSEL"));
        return;
    }
    mlOpen(SEL, 0);
}

static void edOff(void) {
    TBRON = 0;
    ASKF = 0;
    redraw();
}

static void edToggle(void) {
    if (!EXPON) return;
    if (!EDIT && !live()) {
        H->uStatus(T("NOT_RUNNING"));
        return;
    }
    EDIT = !EDIT;
    char r[64];
    if (EDIT) {
        CT->pause = 1;
        ctlCmd("edit on", r, sizeof r);
        EDSEQ = -1;
        edRefresh(1);
    } else {
        ctlCmd("edit off", r, sizeof r);
        ctlCmd("outline", r, sizeof r);
        ctlCmd("terbrush off", r, sizeof r);
        edOff();
    }
    H->uStatus(EDIT ? T("ED_ON") : T("ED_OFF"));
    redraw();
}

/* ---- 시점 슬라이더 · 전체화면 · 카메라 ---- */
static int seekRunNow(void);

static int pendSeekTick(void) {
    if (!H->running()) {
        seekRunNow();
        return 0;
    }
    if (++PENDSN > 150) {
        PENDSEEK = 0;
        H->uStatus(T("RUN_FAIL"));
        return 0;
    }
    return 1;
}

static int retrySeekTick(void) {
    RETRYSEEK = 0;
    seekRunNow();
    return 0;
}

/* 앞 실행이 끝난 뒤: 입력 = 처음부터 그 시각까지의 매크로 입력만 · 파일 = 처음 상태 (session/base) */
static int seekRunNow(void) {
    char a[PN], b[PN];
    size_t n = 0;
    rp(a, "session/timeline.txt");
    char *t = readA(a, &n);
    size_t L = 0;
    char *o = malloc((t ? n : 0) + 1);
    if (!o) {
        free(t);
        return 0;
    }
    for (char *q = t; q && *q;) {
        char *e = strchr(q, '\n');
        size_t ln = e ? (size_t)(e - q + 1) : strlen(q);
        const char *sp = strchr(q, ' ');
        int mac = sp && (sp[1] == 'D' || sp[1] == 'U');
        if (mac && atof(q) <= SEEKMS + 0.05) {
            memcpy(o + L, q, ln);
            L += ln;
        }
        q += ln;
    }
    o[L] = 0;
    free(t);
    rp(b, "session/seek.txt");
    writeA(b, o, L);
    rp(b, "session/rec.txt");
    writeA(b, o, L);
    free(o);
    rp(a, "session/seekwork");
    delTree(a);
    rp(b, "session/base");
    if (exists(b)) copyTree(b, a);
    else mkdirs(a);
    SEEKGO = 1;
    if (!H->run()) {
        SEEKGO = 0;
        if (RETRYSN < 12) {
            RETRYSEEK = 1;
            RETRYSN++;
            tmSet(TM_RETRYSEEK, 250, retrySeekTick);
            return 0;
        }
        RETRYSN = 0;
        PENDSEEK = 0;
        H->uStatus(T("RUN_FAIL"));
        return 0;
    }
    RETRYSN = 0;
    PENDSEEK = 0;
    stf(T("TS_GOING"), SEEKMS / 1000.0);
    return 0;
}

static void seekTo(int ms) { /* 처음부터 그 시각까지 다시 (실행기가 기다리지 않고 빨리 감음) 한 뒤 멈춤 */
    if (!EXPON || !projRoot()) return;
    if (!RUNNING && !PENDSEEK) {
        H->uStatus(T("NOT_RUNNING"));
        return;
    }
    if (live() && CT->replaying) {
        H->uStatus(T("PT_REPLAYING"));
        return;
    }
    if (PENDSEEK || RETRYSEEK) return;
    if (ms < 0) ms = 0;
    if (ms > TMAXMS) ms = TMAXMS;
    /* 지금까지의 입력 전부 (뒤로 갔다가 다시 앞으로 갈 수 있게) */
    if (!TLON) {
        char a[PN], b[PN];
        rp(a, "session/rec.txt");
        rp(b, "session/timeline.txt");
        copyFile(a, b);
        TLON = 1;
    }
    SEEKMS = ms;
    {
        char f[200];
        snprintf(f, sizeof f, "[Emulator] %s", T("TS_LOG"));
        logf_(f, ms / 1000.0);
    }
    if (H->running()) {
        PENDSEEK = 1;
        PENDSN = 0;
        H->stop();
        tmSet(TM_PENDSEEK, 40, pendSeekTick);
        return;
    }
    seekRunNow();
}

static void tsTick(void) { /* 슬라이더 = 지금 게임 시각 · 끝 = 이 실행에서 간 가장 늦은 시각 */
    TSL.on = live() && !CT->replaying;
    if (!live()) return;
    int vt = (int)CT->vt;
    if (!CT->replaying) {
        /* 그 시각에서 다시 갔음 = 뒤 기록은 버림 */
        if (TLON && !CT->pause && CT->frames > 2) {
            TLON = 0;
            TMAXMS = vt;
            int w = 0;
            for (int i = 0; i < NMT; i++)
                if (MTICK[i] <= vt) MTICK[w++] = MTICK[i];
            NMT = w;
        }
        if (!TLON && vt > TMAXMS) TMAXMS = vt;
    }
    if (!TDRAG) {
        TSL.max = TMAXMS / 100;
        TSL.pos = vt / 100;
        if (TSL.pos > TSL.max) TSL.pos = TSL.max;
    }
    if (ASKF != W_TSEC && !TDRAG) snprintf(TSECT, sizeof TSECT, "%.1f", vt / 1000.0);
    snprintf(TTOT, sizeof TTOT, T("TS_TOTAL"), TMAXMS / 1000.0);
}

static void freeToggle(void) { /* 카메라 벗어나기: 게임 카메라를 떠나 자유 시점 / 카메라 맞추기 = 게임 카메라로 */
    if (!live()) {
        H->uStatus(T("NOT_RUNNING"));
        return;
    }
    char r[128];
    if (!ctlCmd(FREEC ? "cam off" : "cam free", r, sizeof r) || strncmp(r, "ok", 2)) {
        H->uStatus(T("ED_CAMFAIL"));
        return;
    }
    FREEC = !FREEC;
    H->uStatus(T(FREEC ? "ST_CAMFREE" : "ST_CAMFIT"));
    if (EDIT) edRefresh(1);
    redraw();
}

/* 전체화면 = 게임 화면만 모니터 가득 (Dev. 의 칸 · 머리 단추 모두 숨김) · F11 (게임 창에서도) · Esc (Dev. 쪽) 로
 * 돌아옴 */
static void fullToggle(void) {
    static const int P[] = {JDH_PANE_TOOLBAR, JDH_PANE_STRIP,  JDH_PANE_PROJECT, JDH_PANE_TABS,
                            JDH_PANE_LOG,     JDH_PANE_STATUS, JDH_PANE_RIGHT};
    if (!H->hide) return;
    FULL = !FULL;
    if (FULL) H->cvShow(TAB, 1); /* Emulator 탭을 띄운 채 */
#ifdef _WIN32
    /* 테두리 없는 창으로 그 모니터 가득 (끝내면 원래 모양 · 크기 · 자리) */
    static WINDOWPLACEMENT wp0;
    static LONG_PTR st0;
    static int had;
    if (FULL && H->main) {
        wp0.length = sizeof wp0;
        had = GetWindowPlacement(H->main, &wp0);
        st0 = GetWindowLongPtrW(H->main, GWL_STYLE);
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        GetMonitorInfoW(MonitorFromWindow(H->main, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongPtrW(
            H->main, GWL_STYLE,
            (st0 & ~(LONG_PTR)(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU)) | WS_POPUP);
        SetWindowPos(H->main, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
#endif
    for (int i = 0; i < (int)(sizeof P / sizeof *P); i++) H->hide(P[i], FULL);
#ifdef _WIN32
    if (!FULL && had && H->main) {
        SetWindowLongPtrW(H->main, GWL_STYLE, st0);
        SetWindowPos(H->main, NULL, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
        SetWindowPlacement(H->main, &wp0);
        had = 0;
    }
#endif
    H->uStatus(FULL ? T("FULL_ON") : T("FULL_OFF"));
    redraw();
}
