/* em_point.h — 화면 찍기 · 일시 정지 · 지점 저장과 불러오기
 * emulator.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- 타이머 (uTimer 는 되풀이 — fn 이 0 을 돌려주면 멈춤) ---- */
typedef int (*TFn)(void);

enum { TM_RESHOT, TM_PENDPT, TM_RETRYPT, TM_PENDSEEK, TM_RETRYSEEK, TM_SHOTTO, TM_N };

typedef struct {
    int id;
    TFn fn;
} Tm;

static Tm TMS[TM_N];

static void tmCb(void *ud) {
    Tm *t = ud;
    if (!t->id) return;
    int id = t->id;
    if (!t->fn || !t->fn()) {
        if (t->id == id) {
            H->uTimerStop(id);
            t->id = 0;
        }
    }
}

static void tmSet(int k, int ms, TFn fn) {
    if (TMS[k].id) H->uTimerStop(TMS[k].id);
    TMS[k].fn = fn;
    TMS[k].id = H->uTimer(ms, tmCb, &TMS[k]);
}

static void tmKill(int k) {
    if (TMS[k].id) {
        H->uTimerStop(TMS[k].id);
        TMS[k].id = 0;
    }
}

/* ---- 프로젝트 일련번호 (project.jbs 의 id = 16자리 16진수 · 없으면 넣음) → ROOT = 설정 폴더/emulator/<id> ---- */
static const char *proj(void) {
    const char *p = H->uProject ? H->uProject() : "";
    return p ? p : "";
}

static void ptUpgrade(void);

static int projRoot(void) {
    const char *pj = proj();
    if (!*pj) return 0;
    char jp[PN];
    pjoin(jp, pj, "project.jbs");
    size_t n = 0;
    char *s = readA(jp, &n);
    if (!s) return 0;
    char id[40] = "";
    for (char *ln = s; ln && *ln;) {
        char *e = strchr(ln, '\n');
        char *a = ln;
        while (*a == ' ' || *a == '\t') a++;
        if (a[0] == 'i' && a[1] == 'd' && (a[2] == ' ' || a[2] == '\t' || a[2] == '=')) {
            char *v = strchr(a, '=');
            if (v) {
                v++;
                while (*v == ' ' || *v == '\t') v++;
                int k = 0;
                while (k < 32 && isxdigit((unsigned char)v[k])) {
                    id[k] = v[k];
                    k++;
                }
                id[k] = 0;
            }
        }
        ln = e ? e + 1 : NULL;
    }
    if (!id[0]) { /* 처음: 무작위 번호를 한 줄 덧붙임 (폴더를 옮겨도 같은 매크로 · 지점) */
        snprintf(id, sizeof id, "%016llx", rnd64());
        size_t L = strlen(s);
        char *o = malloc(L + 64);
        memcpy(o, s, L);
        if (L && s[L - 1] != '\n') o[L++] = '\n';
        L += (size_t)sprintf(o + L, "id = %s\n", id);
        writeA(jp, o, L);
        free(o);
        H->uLog(T("ID_ADDED"));
    }
    free(s);
    const char *cd = H->uConfigDir ? H->uConfigDir() : "";
    if (!cd || !*cd) return 0;
    snprintf(ROOT, sizeof ROOT, "%s/emulator/%s", cd, id);
    mkdirs(ROOT);
    snprintf(PROOT, sizeof PROOT, "%s/emulator", pj);
    /* 지점 · 매크로는 프로젝트 폴더에 (옮기거나 다른 PC 로 복사해도 같이) — 예전 위치 (설정 폴더) 에 있던 것은 한 번
     * 옮김 */
    {
        static const char *K[2] = {"points", "macros"};
        int moved = 0;
        for (int i = 0; i < 2; i++) {
            char a[PN], b[PN];
            rp(a, "%s", K[i]);
            pp(b, "%s", K[i]);
            if (attrOf(a) == 1 && !exists(b)) {
                copyTree(a, b);
                delTree(a);
                moved = 1;
            }
        }
        if (moved) {
            ptUpgrade();
            H->uLog(T("PT_MOVED"));
        }
    }
    return 1;
}

/* ---- 프로젝트에 DisPlayer · obJector 가 있는지 (.jb · .jbl · build 등은 뺌 · 깊이 4) ---- */
typedef struct {
    const char *dir;
    int depth, found;
} ScanCtx;

static void scanDir(ScanCtx *c);

static int icaseEnd(const char *s, const char *suf) {
    size_t a = strlen(s), b = strlen(suf);
    if (a < b) return 0;
    for (size_t i = 0; i < b; i++)
        if (tolower((unsigned char)s[a - b + i]) != suf[i]) return 0;
    return 1;
}

static int icaseEq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return *a == *b;
}

static void scanCb(const char *n, int dir, long long sz, void *ud) {
    ScanCtx *c = ud;
    if (c->found || n[0] == '.') return;
    char p[PN];
    pjoin(p, c->dir, n);
    if (dir) {
        if (c->depth >= 4 || icaseEq(n, "build") || icaseEq(n, "ext") || icaseEq(n, "node_modules") ||
            icaseEq(n, "__pycache__") || strstr(n, "_data"))
            return;
        ScanCtx k = {p, c->depth + 1, 0};
        scanDir(&k);
        c->found |= k.found;
        return;
    }
    if (!(icaseEnd(n, ".jb") || icaseEnd(n, ".jbl")) || sz > 4 * 1024 * 1024) return;
    char *b = readA(p, NULL);
    if (b) {
        c->found = strstr(b, "Use DisPlayer") || strstr(b, "Use obJector");
        free(b);
    }
}

static void scanDir(ScanCtx *c) { dirEach(c->dir, scanCb, c); }

/* ---- 찍기 (uSpawn: jdh run … --shot · 끝나면 BMP 를 읽음) ---- */
static void setMsg(const char *t) { snprintf(MSGT, sizeof MSGT, "%s", t); }

static void redraw(void) {
    if (TAB) H->cvRedraw(TAB);
}

static uint32_t *bmpLoad(const char *path, int *w, int *h) { /* 24 · 32 비트 BMP (아래→위 · 위→아래) → 0x00RRGGBB */
    size_t n = 0;
    unsigned char *b = (unsigned char *)readA(path, &n);
    if (!b) return NULL;
    uint32_t *px = NULL;
    if (n > 54 && b[0] == 'B' && b[1] == 'M') {
        uint32_t off = b[10] | b[11] << 8 | b[12] << 16 | (uint32_t)b[13] << 24;
        int32_t W = (int32_t)(b[18] | b[19] << 8 | b[20] << 16 | (uint32_t)b[21] << 24),
                Hh = (int32_t)(b[22] | b[23] << 8 | b[24] << 16 | (uint32_t)b[25] << 24);
        int bpp = b[28] | b[29] << 8;
        int td = Hh < 0;
        if (td) Hh = -Hh;
        if (W > 0 && Hh > 0 && W <= 16384 && Hh <= 16384 && (bpp == 24 || bpp == 32)) {
            size_t row = bpp == 24 ? (((size_t)W * 3 + 3) & ~(size_t)3) : (size_t)W * 4;
            if (off + row * (size_t)Hh <= n && (px = malloc((size_t)W * Hh * 4))) {
                for (int y = 0; y < Hh; y++) {
                    const unsigned char *r = b + off + row * (size_t)(td ? y : Hh - 1 - y);
                    uint32_t *o = px + (size_t)y * W;
                    for (int x = 0; x < W; x++) {
                        const unsigned char *q = r + (size_t)x * (bpp / 8);
                        o[x] = (uint32_t)q[2] << 16 | (uint32_t)q[1] << 8 | q[0];
                    }
                }
                *w = W;
                *h = Hh;
            }
        }
    }
    free(b);
    return px;
}

/* ✖ */
static int hasX(const char *s, size_t L) {
    for (size_t i = 0; i + 2 < L; i++)
        if ((unsigned char)s[i] == 0xE2 && (unsigned char)s[i + 1] == 0x9C && (unsigned char)s[i + 2] == 0x96) return 1;
    return 0;
}

static int SPID, SHOTTIMEOUT;
static void capture(void);

static int shotTo(void) {
    SHOTTIMEOUT = 1;
    if (SPID) H->uSpawnKill(SPID);
    return 0;
}

static void shotDone(int code, const char *out, void *ud) {
    (void)ud;
    SPID = 0;
    tmKill(TM_SHOTTO);
    int w = 0, h = 0;
    uint32_t *px = code >= 0 && exists(BMP) ? bmpLoad(BMP, &w, &h) : NULL;
    if (px) {
        free(SHOT);
        SHOT = px;
        SW = w;
        SH = h;
        MSGT[0] = 0;
        if (!RUNNING) {
            char t[32];
            nowStr(t, sizeof t, "%H:%M:%S");
            int hh = 0, mm = 0, ss = 0;
            sscanf(t, "%d:%d:%d", &hh, &mm, &ss);
            snprintf(WHEN, sizeof WHEN, T("SHOT_AT"), hh, mm, ss);
        }
        H->uLog(T("LOG_SHOT"));
    } else { /* 오류 줄 (✖ …) 만 골라 보여 줌 */
        char m[2048];
        m[0] = 0;
        size_t ml = 0;
        if (SHOTTIMEOUT) ml = (size_t)snprintf(m, sizeof m, "%s", T("TIMEOUT"));
        for (const char *ln = out ? out : ""; *ln;) {
            const char *e = strchr(ln, '\n');
            size_t L = e ? (size_t)(e - ln) : strlen(ln);
            if (L && L < 600 && hasX(ln, L) && ml + L + 2 < sizeof m) {
                memcpy(m + ml, ln, L);
                ml += L;
                if (m[ml - 1] == '\r') ml--;
                m[ml++] = '\n';
                m[ml] = 0;
            }
            ln = e ? e + 1 : ln + L;
        }
        if (code == -1) snprintf(m, sizeof m, T("NO_JDH"), H->uJdhPath ? H->uJdhPath() : "jdh");
        if (!m[0]) snprintf(m, sizeof m, T(exists(BMP) ? "SHOT_READ_FAIL" : "SHOT_FAIL"), code);
        {
            size_t L = strlen(m);
            while (L && (m[L - 1] == '\n' || m[L - 1] == '\r')) m[--L] = 0;
        }
        setMsg(m);
        logf_(T("LOG_SHOT_FAIL"), MSGT);
    }
    SHOTTIMEOUT = 0;
    BUSY = 0;
    redraw();
    if (AGAIN) {
        AGAIN = 0;
        capture();
    }
}

static int HDRH(void);

/* 화면 단위의 기준: 정한 해상도 · 비율이면 이 모니터의 전체화면 → 탭은 그것을 줄인 모습 (displayX · Y 와 px 가
 * 전체화면과 같음) */
static void refStr(char *v, int n) {
    if (RESW > 0 && RESH > 0) snprintf(v, n, "%dx%d", RESW, RESH);
    else if (RATW > 0 && RATH > 0) snprintf(v, n, "%d:%d", RATW, RATH);
    else
        snprintf(v, n, "%d:%d", LASTW > S(24) + 160 ? LASTW - S(24) : 160,
                 LASTH > HDRH() + S(12) + 120 ? LASTH - HDRH() - S(12) : 120);
}

static void capture(void) {
    if (!TAB || RUNNING) return;
    const char *pj = proj();
    if (!*pj) {
        setMsg(T("NO_PROJECT"));
        redraw();
        return;
    }
    if (BUSY) {
        AGAIN = 1;
        return;
    } /* 찍는 중이면 끝난 뒤 한 번 더 */
    ScanCtx sc = {pj, 0, 0};
    scanDir(&sc);
    if (!sc.found) {
        setMsg(T("NEED_DIS"));
        free(SHOT);
        SHOT = NULL;
        redraw();
        return;
    }
    /* 실행 화면과 같은 크기 · 정한 해상도가 있으면 그것 */
    int w = (LASTW > 0 ? LASTW : 900) - S(24), h = (LASTH > 0 ? LASTH : 600) - HDRH() - S(12);
    if (w < 160) w = 160;
    if (h < 120) h = 120;
    if (RESW > 0 && RESH > 0) {
        w = RESW;
        h = RESH;
    } else resFit(w, h, &w, &h);
    const char *jdh = H->uJdhPath ? H->uJdhPath() : "";
    if (!jdh || !*jdh) {
        char m[PN + 200];
        snprintf(m, sizeof m, T("NO_JDH"), "jdh");
        setMsg(m);
        redraw();
        return;
    }
    rmFile(BMP);
    char sz[40];
    snprintf(sz, sizeof sz, "%dx%d", w, h);
    char rf[48];
    refStr(rf, sizeof rf);
    const char *argv[] = {jdh,      "run", pj,      "--shot", BMP,      "--shot-at", "1",
                          "--size", sz,    "--ref", rf,       "--hide", "--mute",    NULL};
    BUSY = 1;
    SHOTTIMEOUT = 0;
    setMsg(T("SHOOTING"));
    redraw();
    SPID = H->uSpawn(argv, pj, shotDone, NULL);
    if (!SPID) {
        BUSY = 0;
        char m[PN + 200];
        snprintf(m, sizeof m, T("NO_JDH"), jdh);
        setMsg(m);
        redraw();
        return;
    }
    tmSet(TM_SHOTTO, 180000, shotTo); /* 처음 한 번은 실행기 빌드로 오래 걸림 · 최대 3분 */
}

/* ---- 실행 · 일시 정지 · 배속 · 지점 ---- */
static int EDIT, EXPON, FULL, FREEC;
static int TMAXMS, TLON, SEEKMS = -1, SEEKGO, PENDSEEK, PENDSN, RETRYSEEK, RETRYSN, MLSEEN = -1, OBJTICK;
static double MTICK[64];
static int NMT;

static void togglePause(void) {
    if (!live()) {
        H->uStatus(T("NOT_RUNNING"));
        return;
    }
    CT->pause = !CT->pause;
    H->uStatus(CT->pause ? T("ST_PAUSED") : T("ST_RESUMED"));
    logf_(T("LOG_PAUSE"), CT->pause ? T("PAUSE") : T("RESUME"), CT->vt / 1000);
    redraw();
}

static const int SPDS[] = {25, 50, 100, 150, 200, 400, 800};
#define NSPD ((int)(sizeof SPDS / sizeof *SPDS))

static void spdLabel(char *o, int n) {
    if (SPEED % 100 == 0) snprintf(o, n, T("SPEED_D"), SPEED / 100);
    else snprintf(o, n, T("SPEED_G"), SPEED / 100.0);
}

static void setSpeed(int k) {
    SPEED = k;
    if (CT) CT->speed = k;
    stf(T("SPEED_ST"), k / 100.0);
    redraw();
}

static void spdPick(int i, void *ud) {
    (void)ud;
    if (i >= 0 && i < NSPD) setSpeed(SPDS[i]);
}

static void speedMenu(void) { /* 「배속」 단추 → 고르기 */
    char m[600];
    size_t n = 0;
    m[0] = 0;
    for (int i = 0; i < NSPD; i++)
        n += (size_t)snprintf(m + n, sizeof m - n, "%s%g×%s%s", SPDS[i] == SPEED ? "✓ " : "", SPDS[i] / 100.0,
                              SPDS[i] == 100 ? T("NORMAL") : "", i + 1 < NSPD ? "\n" : "");
    H->uMenu(m, spdPick, NULL);
}

static void ptPath(char *o, int k, const char *rest) {
    if (rest[0]) pp(o, "points/%d/%s", k, rest);
    else pp(o, "points/%d", k);
}

/* 지점 = points/N/point.json (게임 시각 · 저장 시각 · 난수 씨 · 배속 · 프레임 · 해상도 …) + inputs.txt (입력) + base/
 * (처음 파일 상태) */
static int jNum(const char *s, const char *key, double *v) {
    char k[64];
    snprintf(k, sizeof k, "\"%s\"", key);
    const char *q = strstr(s, k);
    if (!q) return 0;
    q = strchr(q + strlen(k), ':');
    if (!q) return 0;
    *v = atof(q + 1);
    return 1;
}

static int jStr(const char *s, const char *key, char *o, int on) {
    char k[64];
    snprintf(k, sizeof k, "\"%s\"", key);
    const char *q = strstr(s, k);
    o[0] = 0;
    if (!q) return 0;
    q = strchr(q + strlen(k), ':');
    if (!q) return 0;
    q = strchr(q, '"');
    if (!q) return 0;
    q++;
    int i = 0;
    while (*q && *q != '"' && i < on - 1) o[i++] = *q++;
    o[i] = 0;
    return 1;
}

static char *ptJson(int k) {
    char p[PN];
    ptPath(p, k, "point.json");
    return readA(p, NULL);
}

static int ptInfo(int k, double *at, char *when, int wn) { /* 0 = 없음 */
    char *s = ptJson(k);
    if (!s) return 0;
    double v = 0;
    jNum(s, "gameTimeMs", &v);
    if (at) *at = v;
    if (when) jStr(s, "savedAt", when, wn);
    free(s);
    return 1;
}

static void ptWrite(int k, double at, const char *when, const char *seed, int paused, int frames) {
    char p[PN], b[2048];
    ptPath(p, k, "point.json");
    int n = snprintf(
        b, sizeof b,
        "{\n  \"format\": \"jdh-emulator-point\",\n  \"version\": 1,\n  \"point\": %d,\n  \"gameTimeMs\": %.1f,\n  "
        "\"savedAt\": \"%s\",\n  \"seed\": \"%s\",\n  \"speed\": %g,\n  \"paused\": %s,\n  \"frames\": %d,\n  \"resolution\": "
        "[%d, %d],\n  \"inputs\": \"inputs.txt\",\n  \"files\": \"base\"\n}\n",
        k, at, when, seed, SPEED / 100.0, paused ? "true" : "false", frames, RESW, RESH);
    writeA(p, b, (size_t)n);
}

static void ptUpgrade(void) { /* 예전 지점 (at.txt · seed.txt) → point.json */
    for (int k = 1; k <= MAXPT; k++) {
        char a[PN], sd[PN];
        ptPath(a, k, "at.txt");
        char *s = readA(a, NULL);
        if (!s) continue;
        double at = atof(s);
        char when[64] = "";
        char *t = strchr(s, '\n');
        if (t) {
            t++;
            char *e = strchr(t, '\n');
            if (e) *e = 0;
            snprintf(when, sizeof when, "%s", t);
        }
        free(s);
        ptPath(sd, k, "seed.txt");
        char *q = readA(sd, NULL);
        char seed[40] = "";
        if (q) {
            int i = 0;
            while (i < 39 && q[i] >= '0' && q[i] <= '9') {
                seed[i] = q[i];
                i++;
            }
            seed[i] = 0;
            free(q);
        }
        ptWrite(k, at, when, seed, 0, 0);
        rmFile(a);
        rmFile(sd);
    }
}

static int CURPT; /* 마지막으로 저장 · 불러온 지점 — 지점 메뉴에서 ✓ + 열릴 때 선택 */

static void savePoint(void) {
    if (!live()) {
        H->uStatus(T("PT_ONLYRUN"));
        return;
    }
    if (CT->replaying) {
        H->uStatus(T("PT_REPLAYING"));
        return;
    }
    int k = 0;
    for (int i = 1; i <= MAXPT; i++)
        if (!ptInfo(i, NULL, NULL, 0)) {
            k = i;
            break;
        }
    if (!k) {
        H->uStatus(T("PT_FULL"));
        return;
    }
    int wasPaused = CT->pause;
    CT->pause = 1;
    msleep(60); /* 저장하는 동안 멈춤 (기록 파일이 그 시각에서 끝나게) */
    double at = CT->vt;
    char dir[PN], a[PN], b[PN];
    ptPath(dir, k, "");
    delTree(dir);
    mkdirs(dir);
    rp(a, "session/rec.txt");
    ptPath(b, k, "inputs.txt");
    copyFile(a, b);
    rp(a, "session/base");
    ptPath(b, k, "base");
    if (exists(a)) copyTree(a, b);
    else mkdirs(b);
    char seed[40] = "";
    {
        rp(a, "session/seed.txt");
        char *q = readA(a, NULL);
        if (q) {
            int i = 0;
            while (i < 39 && q[i] >= '0' && q[i] <= '9') {
                seed[i] = q[i];
                i++;
            }
            seed[i] = 0;
            free(q);
        }
    }
    char ws[40];
    nowStr(ws, sizeof ws, "%Y-%m-%d %H:%M:%S");
    ptWrite(k, at, ws, seed, wasPaused, CT->frames);
    CURPT = k;
    CT->pause = wasPaused;
    char m[300];
    snprintf(m, sizeof m, T("PT_SAVED"), k, at / 1000);
    H->uStatus(m);
    logf_("[Emulator] %s", m);
}

static int PENDPT, PENDN, RETRYPT, RETRYN; /* 실행 중에 지점을 고르면: ■ 로 멈추고 실행이 정말 끝난 뒤에 불러옴 */
static void loadPoint(int k);

static int pendPtTick(void) {
    if (!H->running()) {
        int k = PENDPT;
        PENDPT = 0;
        if (k) loadPoint(k);
        return 0;
    }
    if (++PENDN > 150) {
        PENDPT = 0;
        H->uStatus(T("RUN_FAIL"));
        return 0;
    }
    return 1;
}

static int retryPtTick(void) {
    int k = RETRYPT;
    RETRYPT = 0;
    if (k) loadPoint(k);
    return 0;
}

static void loadPoint(int k) {
    double at;
    if (!ptInfo(k, &at, NULL, 0)) return;
    if (PENDPT || RETRYPT) return; /* 이미 불러오는 중 */
    if (H->running()) {
        PENDPT = k;
        PENDN = 0;
        H->stop();
        tmSet(TM_PENDPT, 40, pendPtTick);
        H->uStatus(T("PT_STOPPING"));
        return;
    }
    char a[PN], b[PN];
    ptPath(a, k, "work");
    delTree(a);
    ptPath(b, k, "base");
    copyTree(b, a); /* 지점의 파일 = 처음 상태에서 다시 */
    rp(a, "session");
    mkdirs(a);
    ptPath(a, k, "inputs.txt");
    rp(b, "session/rec.txt");
    copyFile(a, b);
    {
        char *js = ptJson(k), seed[40] = "";
        if (js) {
            jStr(js, "seed", seed, sizeof seed);
            free(js);
        }
        rp(b, "session/seed.txt");
        writeA(b, seed, strlen(seed));
    }
    rp(b, "session/base");
    delTree(b);
    ptPath(a, k, "base");
    copyTree(a, b);
    LOADPT = k;
    CURPT = k;
    if (!H->run()) { /* 앞 실행을 막 끝낸 직후에는 편집기가 아직 바쁠 수 있음 — 0.25 초마다 다시 (≤ 3 초) */
        LOADPT = 0;
        if (RETRYN < 12) {
            RETRYPT = k;
            RETRYN++;
            tmSet(TM_RETRYPT, 250, retryPtTick);
            return;
        }
        RETRYN = 0;
        H->uStatus(T("RUN_FAIL"));
        logf_("[Emulator] %s", T("RUN_FAIL"));
        return;
    }
    RETRYN = 0;
    char m[300];
    snprintf(m, sizeof m, T("PT_GOTO"), k, at / 1000);
    H->uStatus(m);
    logf_("[Emulator] %s", m);
}

static int PTMAP[32];

static void delAllPick(int i, void *ud) {
    (void)ud;
    if (i == 1) {
        char d[PN];
        pp(d, "points");
        delTree(d);
        H->uStatus(T("PT_DELETED_ALL"));
    }
}

static void ptPick(int i, void *ud) {
    (void)ud;
    if (i < 0 || i >= 32) return;
    int v = PTMAP[i];
    if (v > 0 && v <= MAXPT) loadPoint(v);
    else if (v > 100 && v <= 100 + MAXPT) {
        char d[PN];
        ptPath(d, v - 100, "");
        delTree(d);
        H->uStatus(T("PT_DELETED"));
    } else if (v == 200) {
        char m[600];
        snprintf(m, sizeof m, "%s\n%s\n%s", T("PT_ASK_ALL"), T("DEL_ALL"), T("RES_CANCEL"));
        H->uMenu(m, delAllPick, NULL);
    }
}

static void pointMenu(void) {
    if (!projRoot()) return;
    char m[4096];
    size_t n = 0;
    int k = 0, any = 0;
    m[0] = 0;
    for (int i = 1; i <= MAXPT; i++) {
        double at;
        char when[64];
        if (!ptInfo(i, &at, when, 64)) continue;
        any = 1;
        char t[200];
        snprintf(t, sizeof t, T("PT_ITEM"), i, at / 1000, when);
        n += (size_t)snprintf(m + n, sizeof m - n, "%s%s%s", k ? "\n" : "", i == CURPT ? "✓ " : "", t);
        PTMAP[k++] = i;
    }
    if (!any) {
        n += (size_t)snprintf(m + n, sizeof m - n, "%s", T("PT_NONE"));
        PTMAP[k++] = 0;
    } else {
        n += (size_t)snprintf(m + n, sizeof m - n, "\n-");
        for (int i = 1; i <= MAXPT; i++) {
            if (!ptInfo(i, NULL, NULL, 0)) continue;
            char t[80];
            snprintf(t, sizeof t, T("PT_N"), i);
            n += (size_t)snprintf(m + n, sizeof m - n, "\n%s · %s", T("DEL"), t);
            PTMAP[k++] = 100 + i;
        }
        n += (size_t)snprintf(m + n, sizeof m - n, "\n%s", T("DEL_ALL"));
        PTMAP[k++] = 200;
    }
    H->uMenu(m, ptPick, NULL);
}

static uintptr_t NATH;
static int NATON, NATX, NATY, NATW, NATH_; /* 게임 창을 끼울 OS 창 (cvNative) · 보임 · 자리 */

static void natPlace(int on, int x, int y, int w, int h) {
    if (!TAB || !H->cvNative) return;
    if (!on) {
        if (NATON || !NATH) {
            NATH = H->cvNative(TAB, 0, 0, 0, 0);
            NATON = 0;
        }
        return;
    }
    if (NATON && x == NATX && y == NATY && w == NATW && h == NATH_) return;
    NATX = x;
    NATY = y;
    NATW = w;
    NATH_ = h;
    NATON = 1;
    NATH = H->cvNative(TAB, x, y, w, h);
}

static int NATSHOWN; /* 게임이 첫 화면을 그림 (frames > 0) → 보임 */

static void seedEnv(void) {
    char q[PN];
    rp(q, "session/seed.txt");
    char *s = readA(q, NULL);
    if (s) {
        char v[40];
        int i = 0;
        while (i < 39 && s[i] >= '0' && s[i] <= '9') {
            v[i] = s[i];
            i++;
        }
        v[i] = 0;
        free(s);
        H->uRunEnv("JDH_RUN_SEED", v);
    }
}
