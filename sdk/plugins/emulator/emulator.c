/* Emulator — JawBreaker Dev. 공식 플러그인 (API II · OS 공통 칸 · 0.10.1 — Windows · 리눅스 Dev. 가 같은 소스)
 *   도구 막대 ▣ 단추 · ☰ · Ctrl+Shift+E 로 엶 · 탭 줄에 늘 「초기 실행 예시」 탭 (프로젝트를 열면 맨 앞에)
 *   ① 실행 전: 그 프로젝트를 창을 숨긴 채 실행해 시작 직후 (게임 시각 1 ms) 를 탭 크기로 찍어 보여 줌 (jdh run …
 *     --shot --hide)
 *      DisPlayer 나 obJector 가 필요 (화면을 여는 프로젝트만) · 저장할 때마다 다시 찍음 · 「다시 찍기」
 *   ② ▶ 실행 (🐞 도) = 게임 창이 이 탭 안에 끼워져 돎 (cvNative → 실행기의 JDH_RUN_EMBED · Windows = HWND · 리눅스 = X11 창)
 *      「일시 정지」 · Alt+Space = 게임 시계째 멈춤 / 계속 · 「배속」 = 0.25× ~ 8×
 *   ③ 「지점 저장」 = 처음부터 지금까지의 입력 + 처음 파일 상태 + 난수 씨 · 9개까지 · 「지점 불러오기」 = 그 지점까지
 *     다시 재생한 뒤 멈춤
 *   ④ 「매크로」 = 실행 창 왼쪽 칸 (켜고 끔): 5개 (프로젝트/emulator/macros) · 줄마다 ▸ 로 명령 줄 펼치기 · 명령어
 *     도움말도 펼칠 때만 · 줄 코드 (JB · 파이썬 형식) · 편집은 Dev. 편집기에서 (Ctrl+S 로 반영)
 *   ⑤ 화면 해상도 = Dev. 설정 「기능」 탭의 「Emulator 화면」 단추 (가로×세로 · 0 = 탭에 맞춤)
 *   ⑥ 「편집」 (시범적 기능) = 일시 정지한 채 오브젝트를 고르고 손잡이로 옮기기 · 돌리기 · 크기 · 피벗 — 오른쪽 칸
 *     (칸을 누르면 값 입력)
 *      「오브젝트」 도구 창 (왼쪽 줄) = 실행 중인 오브젝트 트리 · 누르면 강조 + ModelList 에 그것만
 *   OS 공통 칸 (u* · cv*) 만 씀 — 글 = UTF-8 · Windows 전용은 전체화면 때 창 최대화 · Alt+Space 키 훅 (Dev. 쪽 포커스) 뿐
 *   만들기: jdh plugin build sdk/plugins/emulator --all → jdh plugin pack sdk/plugins/emulator
 */
#include "em_util.h" /* 상태 · 파일 도구 */
#include "em_point.h" /* 화면 찍기 · 일시 정지 · 지점 저장과 불러오기 */
#include "em_run.h" /* 실행 시작과 끝 · 단추 */
#include "em_macro.h" /* 매크로 */
#include "em_edit.h" /* 편집 값 · 코드에 쓰기 */
#include "em_seek.h" /* 시점 옮기기 · 자유 시점 · 전체화면 */
#include "em_objects.h" /* 오브젝트 목록 · 층 · 장면 */
#include "em_draw.h" /* 탭 그리기 · 묻는 창 · 키 */

static unsigned LASTSIG;

static void tick(void *ud) { /* 0.2초마다: 실행 상태 → 글 · 단추 */
    (void)ud;
    macIdle();
    if (!RUNNING) return;
    if (!H->running()) {
        onRunEnd();
        return;
    }
    if (!live()) return;
    {
        static int lastFR = -1;
        if (lastFR < 0 || CT->fullReq < lastFR) lastFR = CT->fullReq;
        if (CT->fullReq != lastFR) {
            lastFR = CT->fullReq;
            fullToggle();
        }
    }
    /* 게임 창에서 F11 */
    {
        static int lastRR = -1;
        if (lastRR < 0 || CT->recReq < lastRR) lastRR = CT->recReq;
        if (CT->recReq != lastRR) {
            lastRR = CT->recReq;
            if (live()) macRec(MRECING >= 0 ? MRECING : MSEL);
        }
    } /* 게임 창 Alt+R */
    if (CT->frames > 0 && !NATSHOWN) {
        NATSHOWN = 1;
        redraw();
        H->uLog(T("LOG_EMBED"));
    }
    char w[200];
    if (CT->replaying) snprintf(w, sizeof w, T("ST_REPLAY"), CT->vt / 1000);
    else
        snprintf(w, sizeof w, T("ST_LINE"), CT->paused ? T("ST_P") : T("ST_R"), CT->vt / 1000,
                 CT->macroRun ? T("ST_MACRO") : "");
    if (SPEED != 100) {
        size_t n = strlen(w);
        snprintf(w + n, sizeof w - n, " · %g×", SPEED / 100.0);
    }
    snprintf(WHEN, sizeof WHEN, "%s", w);
    if (EDIT) edRefresh(0);
    if (EXPON) {
        tsTick();
        if (!CT->replaying) {
            mlPoll();
            if (OBJP && (CT->paused || ++OBJTICK % 5 == 0)) objRefresh(0);
        }
    }
    unsigned sg = 2166136261u;
    for (const char *q = WHEN; *q; q++) sg = (sg ^ (unsigned char)*q) * 16777619u;
    sg = (sg ^ (unsigned)CT->pause) * 16777619u;
    sg = (sg ^ (unsigned)TSL.pos) * 16777619u;
    sg = (sg ^ (unsigned)TSL.max) * 16777619u;
    sg = (sg ^ (unsigned)TSL.on) * 16777619u;
    sg = (sg ^ (unsigned)NMT) * 16777619u;
    if (sg != LASTSIG) {
        LASTSIG = sg;
        redraw();
    }
}

/* ---- 화면 해상도 (설정 「기능」 탭의 단추) ---- */
static void resPath(char *o) {
    const char *cd = H->uConfigDir ? H->uConfigDir() : "";
    if (!cd || !*cd) {
        o[0] = 0;
        return;
    }
    snprintf(o, PN, "%s/emulator/screen.txt", cd);
}

static void resLoad(void) { /* 「가로 세로 비율가로 비율세로」 · 앞의 둘만 있는 예전 파일은 비율 16:9 */
    char p[PN];
    resPath(p);
    if (!p[0]) return;
    char *b = readA(p, NULL);
    if (!b) return;
    int w = 0, h = 0, rw = 16, rh = 9, n = sscanf(b, "%d %d %d %d", &w, &h, &rw, &rh);
    free(b);
    if (n >= 2 && w >= 0 && h >= 0 && w <= 8192 && h <= 8192) {
        RESW = w;
        RESH = h;
    }
    if (n == 4 && rw >= 0 && rh >= 0 && rw <= 8192 && rh <= 8192 && !rw == !rh) {
        RATW = rw;
        RATH = rh;
    }
}

static void resSave(void) {
    char p[PN];
    resPath(p);
    if (!p[0]) return;
    char d[PN];
    snprintf(d, sizeof d, "%s", p);
    char *s = strrchr(d, '/');
    if (s) {
        *s = 0;
        mkdirs(d);
    }
    char b[64];
    int n = snprintf(b, sizeof b, "%d %d %d %d\n", RESW, RESH, RATW, RATH);
    writeA(p, b, (size_t)n);
}

static void resAsk(const char *txt, void *ud) { /* 16:9 = 비율 · 1280x720 = 픽셀 · 0 = 칸을 꽉 채움 */
    (void)ud;
    if (!txt) return;
    long v[2] = {0, 0};
    int k = 0;
    const char *q = txt;
    if (strchr(txt, '-')) {
        H->uStatus(T("RES_BAD"));
        return;
    }
    while (*q && k < 2) {
        while (*q && !isdigit((unsigned char)*q)) q++;
        if (!*q) break;
        char *e;
        v[k++] = strtol(q, &e, 10);
        q = e;
    }
    long x = v[0], y = v[1];
    int ratio = strchr(txt, ':') != NULL;
    int bad = !k || x > 8192 || y > 8192 || !x != !y || (x && (ratio ? x > y * 8 || y > x * 8 : x < 64 || y < 64));
    if (bad) {
        H->uStatus(T("RES_BAD"));
        return;
    }
    if (!x) RESW = RESH = RATW = RATH = 0;
    else if (ratio) {
        RESW = RESH = 0;
        RATW = (int)x;
        RATH = (int)y;
    } else {
        RESW = (int)x;
        RESH = (int)y;
    }
    resSave();
    redraw();
    if (!RUNNING) tmSet(TM_RESHOT, 100, reshotTick);
    if (!x) H->uStatus(T("RES_FITSET"));
    else stf(T(ratio ? "RES_RATSET" : "RES_SET"), (int)x, (int)y);
}

static void openRes(void *ud) {
    (void)ud;
    char init[40];
    if (RESW) snprintf(init, sizeof init, "%dx%d", RESW, RESH);
    else if (RATW) snprintf(init, sizeof init, "%d:%d", RATW, RATH);
    else strcpy(init, "0");
    H->uAsk(T("RES_ASK"), init, resAsk, NULL);
}

/* ---- 사건 · 시작 ---- */
static void openTab(void *ud) {
    (void)ud;
    H->cvShow(TAB, 1);
    if (!SHOT && !BUSY && !RUNNING) capture();
}

static int samePath(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        char x = *a == '\\' ? '/' : *a, y = *b == '\\' ? '/' : *b;
#ifdef _WIN32
        x = (char)tolower((unsigned char)x);
        y = (char)tolower((unsigned char)y);
#endif
        if (x != y) return 0;
    }
    return !*a && !*b;
}

static void onEvent(int ev, const char *arg, void *ud) {
    (void)ud;
    /* 늘 있는 탭 · 찍기는 탭을 볼 때 */
    if (ev == JDH_EV_PROJECT) {
        ROOT[0] = 0;
        PROOT[0] = 0;
        free(SHOT);
        SHOT = NULL;
        WHEN[0] = 0;
        free(MTEXT);
        MTEXT = NULL;
        MERR[0] = 0;
        H->cvShow(TAB, 0);
        WANTSHOT = 1;
        mredraw();
    } else if (ev == JDH_EV_SAVE) {
        /* 매크로 파일 = 그 탭에 반영 */
        char mp[PN];
        if (ROOT[0]) {
            macPath(mp, MSEL);
            if (arg && samePath(arg, mp)) {
                free(MTEXT);
                MTEXT = macLoad(MSEL);
                macCheck();
                mredraw();
                return;
            }
        }
        WANTSHOT = 2; /* 저장할 때마다 게임을 띄우지 않음 — 다음에 이 탭을 볼 때 한 번만 다시 찍음 */
    } else if (ev == JDH_EV_RUN) onRun();
    else if (ev == JDH_EV_RUNEND) onRunEnd();
    else if (ev == JDH_EV_THEME) {
        redraw();
        mredraw();
        if (OBJP) H->cvRedraw(OBJP);
    }
}
#ifdef _WIN32
/* Dev. 쪽에 포커스가 있을 때도 (게임 창 안에서는 실행기가 직접) */
static int onKeyW(UINT msg, WPARAM wp, LPARAM lp, HWND to, void *ud) {
    (void)to;
    (void)ud;
    if (msg == WM_SYSKEYDOWN && wp == VK_SPACE && live()) {
        if (!(lp & 0x40000000)) togglePause();
        return 1;
    }
    if (FULL && msg == WM_KEYDOWN && wp == VK_ESCAPE) {
        fullToggle();
        return 1;
    }
    if (msg == WM_KEYDOWN && wp == VK_F11 && (FULL || H->cvShown(TAB))) {
        fullToggle();
        return 1;
    }
    return 0;
}
#endif
/* 실행 중인 게임에 제어 명령 (tool · sel · edit …) — 시험 · 다른 플러그인 */
JDH_PLUGIN int emulator_ctl(const char *c, char *rep, int cap) { return ctlCmd(c, rep, cap); }

/* Recorder (하위 플러그인) 가 씀: 이 프로젝트의 매크로 k (1 ~ 5) 를 실행기 입력 줄 ("ms d|u 키") 로 — 돌려줌 = 길이 ·
 * 없음 0 · 오류 -1 (err) · 칸이 작음 -2 */
JDH_PLUGIN int emulator_macro_keys(int k, char *out, int cap, char *err, int en) {
    if (err && en > 0) err[0] = 0;
    if (out && cap > 0) out[0] = 0;
    if (k < 1 || k > NMAC || !projRoot()) return 0;
    char *src = macLoad(k - 1);
    if (!src || !*src) {
        free(src);
        return 0;
    }
    char e[400] = "";
    char *c = macCompile(src, e, sizeof e);
    free(src);
    if (!c) {
        if (err && en > 0) snprintf(err, (size_t)en, "%s", e);
        return -1;
    }
    int n = (int)strlen(c);
    if (n + 1 > cap) {
        free(c);
        return -2;
    }
    memcpy(out, c, (size_t)n + 1);
    free(c);
    return n;
}

/* 메뉴 글 (첫 줄 주석) */
JDH_PLUGIN void emulator_macro_name(int k, char *out, int cap) {
    if (!out || cap <= 0) return;
    out[0] = 0;
    if (k < 1 || k > NMAC || !projRoot()) return;
    macName(k - 1, out, cap);
}

/* 설정의 「Emulator 화면」 해상도 (0 = 탭에 맞춤) */
JDH_PLUGIN int emulator_res(int *w, int *h) {
    if (w) *w = RESW;
    if (h) *h = RESH;
    return RESW > 0 && RESH > 0;
}

JDH_PLUGIN int emulator_ui(
    const char *c, char *rep,
    int cap) { /* 탭을 손 대신 — "click <단추 글>" · "loadpt N" · "sel" (고른 것 글) · "objects" (오브젝트 창을 엶 · 보이면 1) — 시험 */
    if (!H || !c) return 0;
    if (rep && cap) rep[0] = 0;
    if (!strncmp(c, "click ", 6)) {
        for (int i = 0; i < HTAB.n; i++) {
            int id = HTAB.h[i].id;
            if (id > 0 && id < 200 && !strcmp(LBL[id], c + 6)) {
                tabAct(id);
                return 1;
            }
        }
        return 0;
    }
    if (!strncmp(c, "loadpt ", 7)) {
        int k = atoi(c + 7);
        if (k < 1 || k > MAXPT) return 0;
        loadPoint(k);
        return 1;
    }
    if (!strcmp(c, "sel")) {
        if (rep && cap) snprintf(rep, (size_t)cap, "%s", SELLAB);
        return SEL[0] != 0;
    }
    if (!strcmp(c, "objects")) {
        if (!OBJP) return 0;
        H->cvShow(OBJP, 1);
        return H->cvShown(OBJP);
    }
    if (!strcmp(c, "pause")) {
        togglePause();
        return 1;
    }
    /* CI: 전체화면 켜기 / 끄기 (켜면 머리 단추가 숨으므로 손 대신) · 돌려준 값 = 지금 전체화면인지 */
    if (!strcmp(c, "full")) {
        fullToggle();
        return FULL;
    }
    /* CI: 왼쪽 아래 장면 메뉴의 k 번째 */
    if (!strncmp(c, "scene ", 6)) {
        scRefresh();
        int k = atoi(c + 6);
        if (k < 0 || k >= NSC) return 0;
        scPick(k, NULL);
        return 1;
    }
    return 0;
}

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (!JDH_HAS_PORTABLE(h) || !h->cvTab || !h->uSpawn || !h->uTimer) return 0; /* OS 공통 칸 (0.10.1 Dev.) */
    H = h;
    SC = h->cvScale ? h->cvScale() : 100;
    if (SC < 50 || SC > 400) SC = 100;
    char tmp[PN];
    tmpDir(tmp, sizeof tmp);
    snprintf(BMP, sizeof BMP, "%s/jdh-emulator-%lu.bmp", tmp, pidNow());
    snprintf(CTLF, sizeof CTLF, "%s/jdh-emulator-%lu.ctl", tmp, pidNow());
    {
        char *z = calloc(1, sizeof(EmuCtl));
        if (z) {
            writeA(CTLF, z, sizeof(EmuCtl));
            free(z);
        }
    }
    ctlMap();
    srand((unsigned)time(NULL) ^ (unsigned)pidNow());
#ifdef _WIN32
    /* 「편집」 = 시범적 기능 (Dev. 설정의 스위치가 넘겨 줌) */
    {
        char ev[8] = "";
        DWORD k = GetEnvironmentVariableA("JDH_EXPERIMENTAL", ev, sizeof ev);
        EXPON = k && k < sizeof ev && ev[0] == '1';
    }
#else
    {
        const char *ev = getenv("JDH_EXPERIMENTAL");
        EXPON = ev && ev[0] == '1';
    }
#endif
    TAB = h->cvTab(T("TAB"), drawTab, inTab, NULL);
    if (!TAB) return 0;
    if (EXPON && h->cvPanel) OBJP = h->cvPanel(T("OBJ_TITLE"), "◫", drawObj, inObj, NULL);
    resLoad();
    h->uTimer(200, tick, NULL);
    h->uCommand(T("MENU"), "Ctrl+Shift+E", openTab, NULL);
    h->uButton("▣", T("BTN_TIP"), openTab, NULL); /* 도구 막대 「셸 열기」 왼쪽 */
    h->uOn(onEvent, NULL);
#ifdef _WIN32
    if (h->key) h->key(onKeyW, NULL);
#endif
    if (h->uSetting) h->uSetting(T("RES_BTN"), openRes, NULL); /* 설정 「기능」 탭 */
    if (!h->uRunEnv || !h->cvNative) H->uLog(T("NO_RUNENV"));
    if (*proj()) {
        h->cvShow(TAB, 0);
        WANTSHOT = 1;
    } /* 이미 프로젝트가 열려 있으면 · 찍기는 탭을 볼 때 */
    H->uLog(T("LOG_ON"));
    return 1;
}

JDH_PLUGIN void jdh_plugin_stop(void) {
    if (SPID && H) H->uSpawnKill(SPID);
    free(SHOT);
    SHOT = NULL;
    rmFile(BMP);
    ctlUnmap();
    rmFile(CTLF);
}
