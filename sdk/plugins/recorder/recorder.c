/* Recorder — Emulator 하위 공식 플러그인
 *
 *   도구 막대의 ⏺ 단추 → 녹화 메뉴: 매크로 (Emulator 매크로 1 ~ 5 · 없음) · 해상도 · 화질 · fps · 저장 위치 · 소리
 *     녹음 (켜고 끔) · ● 녹화 / ■ 중지
 *   녹화 = 화면에 보이지 않는 녹화 (렌더리스): jdh run <프로젝트> --hide --mute --record 파일 …
 *     실행기가 게임 시계를 프레임마다 정확히 넘기며 (rec.c · 걸음 시계) 그린 그림을 바로 영상 파일로 — 실제 시간보다
 *       빠르거나 느려도 영상은 정확한 fps
 *     Windows = MP4 (H.264 · Media Foundation) · 리눅스 = AVI (MJPEG) · 게임 소리도 함께 담음 (MP4 = AAC · AVI = PCM)
 *   ■ 중지 = 멈춤 파일을 만듦 → 실행기가 마지막 프레임까지 써서 파일을 닫음 (10 초 안에 안 끝나면 끊음)
 *   설정은 프로젝트마다 <프로젝트>/emulator/recorder.json · 매크로는 Emulator 의 것 (emulator_macro_keys 로 받아 옴)
 *   OS 공통 칸 (u* · 0.10.1 / 0.10.2) 만 씀 → 같은 소스가 Windows (recorder.dll) · 리눅스 (recorder.so)
 */
#include "jdh_plugin.h"
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static const JdhHost *H;

static const char *T(const char *k) { return jdhTrU(H, "recorder", k); }

#define PN 1024
#define NMAC 5
/* 0 = 게임 창 그대로 · -1 = Emulator 설정 */
static const int RESW[] = {0, -1, 1280, 1920, 2560, 3840}, RESH[] = {0, -1, 720, 1080, 1440, 2160};
#define NRES 6
static const int KBPS[] = {3000, 8000, 16000, 40000}; /* 화질: 낮음 · 보통 · 높음 · 매우 높음 */
#define NQ 4
static const int FPS[] = {24, 30, 60, 120};
#define NFPS 4

/* 설정 (프로젝트마다) */
static int MAC, RES, Q = 1, FPSI = 2, SND = 1;
static char OUTP[PN];
/* 녹화 상태 */
static int SPAWN, STOPT, TIMER, STOPPED;
static long long STOP_AT;
static char STOPF[PN], STATF[PN], MACF[PN], CUR[PN];
static int FRAMES, STARTEDREC, EARLY;
static double GAMEMS;

/* ── 파일 (UTF-8 경로) ── */
#ifdef _WIN32
static void wpath(const char *p, wchar_t *w) {
    MultiByteToWideChar(CP_UTF8, 0, p, -1, w, PN);
    w[PN - 1] = 0;
    for (wchar_t *q = w; *q; q++)
        if (*q == L'/') *q = L'\\';
}

static FILE *uopen(const char *p, const char *m) {
    wchar_t w[PN], wm[8];
    wpath(p, w);
    MultiByteToWideChar(CP_UTF8, 0, m, -1, wm, 8);
    return _wfopen(w, wm);
}

static int uexists(const char *p) {
    wchar_t w[PN];
    wpath(p, w);
    return GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES;
}

static void umkdir(const char *p) {
    wchar_t w[PN];
    wpath(p, w);
    CreateDirectoryW(w, NULL);
}

static void uremove(const char *p) {
    wchar_t w[PN];
    wpath(p, w);
    DeleteFileW(w);
}

#define SEP "\\"
#else
static FILE *uopen(const char *p, const char *m) { return fopen(p, m); }

static int uexists(const char *p) {
    struct stat s;
    return stat(p, &s) == 0;
}

static void umkdir(const char *p) { mkdir(p, 0755); }

static void uremove(const char *p) { unlink(p); }

#define SEP "/"
#endif
static void mkdirs(const char *p) { /* 그 폴더까지 (마지막 칸 포함) */
    char b[PN];
    snprintf(b, sizeof b, "%s", p);
    for (char *q = b + 1; *q; q++)
        if (*q == '/' || *q == '\\') {
            char c = *q;
            *q = 0;
            if (!(q == b + 2 && b[1] == ':')) umkdir(b);
            *q = c;
        }
    umkdir(b);
}

static char *readAll(const char *p) {
    FILE *f = uopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0 || n > (1 << 20)) {
        fclose(f);
        return NULL;
    }
    char *s = (char *)malloc((size_t)n + 1);
    if (!s) {
        fclose(f);
        return NULL;
    }
    size_t r = fread(s, 1, (size_t)n, f);
    s[r] = 0;
    fclose(f);
    return s;
}

static const char *proj(void) {
    const char *p = H->uProject ? H->uProject() : "";
    return p ? p : "";
}

static const char *baseOf(const char *p) {
    const char *b = p;
    for (const char *q = p; *q; q++)
        if (*q == '/' || *q == '\\') b = q + 1;
    return b;
}

static void cfgPath(char *o) { snprintf(o, PN, "%s" SEP "emulator" SEP "recorder.json", proj()); }

/* ── 설정 JSON (작은 꼴 · 우리가 쓴 것만 읽음) ── */
static int jInt(const char *s, const char *k, int d) {
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", k);
    const char *p = strstr(s, pat);
    if (!p) return d;
    p = strchr(p + strlen(pat), ':');
    return p ? atoi(p + 1) : d;
}

static void jStr(const char *s, const char *k, char *o, int cap) {
    o[0] = 0;
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", k);
    const char *p = strstr(s, pat);
    if (!p) return;
    p = strchr(p + strlen(pat), ':');
    if (!p) return;
    p = strchr(p, '"');
    if (!p) return;
    p++;
    int n = 0;
    while (*p && *p != '"' && n < cap - 1) {
        if (*p == '\\' && p[1]) {
            p++;
            o[n++] = *p == 'n' ? '\n' : *p;
            p++;
        } else o[n++] = *p++;
    }
    o[n] = 0;
}

static void cfgLoad(void) {
    MAC = 0;
    RES = 0;
    Q = 1;
    FPSI = 2;
    SND = 1;
    OUTP[0] = 0;
    if (!*proj()) return;
    char p[PN];
    cfgPath(p);
    char *s = readAll(p);
    if (!s) return;
    MAC = jInt(s, "macro", 0);
    if (MAC < 0 || MAC > NMAC) MAC = 0;
    int w = jInt(s, "width", 0), h = jInt(s, "height", 0);
    RES = 0;
    for (int i = 0; i < NRES; i++)
        if (RESW[i] == w && RESH[i] == h) RES = i;
    int k = jInt(s, "kbps", KBPS[1]);
    Q = 1;
    for (int i = 0; i < NQ; i++)
        if (KBPS[i] == k) Q = i;
    int f = jInt(s, "fps", 60);
    FPSI = 2;
    for (int i = 0; i < NFPS; i++)
        if (FPS[i] == f) FPSI = i;
    SND = jInt(s, "sound", 1) != 0;
    jStr(s, "output", OUTP, PN);
    free(s);
}

static void jEsc(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') fputc('\\', f);
        fputc(*s, f);
    }
    fputc('"', f);
}

static void cfgSave(void) {
    if (!*proj()) return;
    char d[PN];
    snprintf(d, PN, "%s" SEP "emulator", proj());
    umkdir(d);
    char p[PN];
    cfgPath(p);
    FILE *f = uopen(p, "wb");
    if (!f) return;
    fprintf(
        f,
        "{\n  \"format\": \"jdh-recorder\",\n  \"version\": 1,\n  \"macro\": %d,\n  \"width\": %d,\n  \"height\": %d,\n  "
        "\"kbps\": %d,\n  \"fps\": %d,\n  \"sound\": %d,\n  \"output\": ",
        MAC, RESW[RES], RESH[RES], KBPS[Q], FPS[FPSI], SND);
    jEsc(f, OUTP);
    fprintf(f, "\n}\n");
    fclose(f);
}

/* ── Emulator 에게 묻기 (부모 플러그인의 내보낸 함수) ── */
typedef int (*MacKeysFn)(int, char *, int, char *, int);
typedef void (*MacNameFn)(int, char *, int);
typedef int (*ResFn)(int *, int *);

static void *emuSym(const char *n) {
    if (!H->uPlugin || !H->uSym) return NULL;
    void *m = H->uPlugin("emulator");
    return m ? H->uSym(m, n) : NULL;
}

static void macLabel(int k, char *o, int cap) {
    if (k == 0) {
        snprintf(o, (size_t)cap, "%s", T("MAC_NONE"));
        return;
    }
    char nm[160] = "";
    MacNameFn fn = (MacNameFn)emuSym("emulator_macro_name");
    if (fn) fn(k, nm, sizeof nm);
    if (*nm) snprintf(o, (size_t)cap, "%d · %s", k, nm);
    else snprintf(o, (size_t)cap, "%s %d", T("MAC"), k);
}

static void resLabel(int i, char *o, int cap) {
    if (RESW[i] == 0) snprintf(o, (size_t)cap, "%s", T("RES_GAME"));
    else if (RESW[i] < 0) {
        int w = 0, h = 0;
        ResFn fn = (ResFn)emuSym("emulator_res");
        if (fn && fn(&w, &h)) snprintf(o, (size_t)cap, "%s (%d×%d)", T("RES_EMU"), w, h);
        else snprintf(o, (size_t)cap, "%s (%s)", T("RES_EMU"), T("RES_FIT"));
    } else snprintf(o, (size_t)cap, "%d×%d", RESW[i], RESH[i]);
}

static const char *qLabel(int i) {
    static const char *K[] = {"Q_LOW", "Q_MID", "Q_HIGH", "Q_MAX"};
    return T(K[i]);
}

/* ── 저장 위치 ── */
static const char *defExt(void) {
#ifdef _WIN32
    return ".mp4";
#else
    return ".avi"; /* 리눅스 실행기는 AVI (MJPEG) 만 */
#endif
}

static void nextOut(char *o) { /* 고른 파일 (있으면 -2 · -3 …) · 안 골랐으면 <프로젝트>/recordings/<이름>-날짜시각 */
    char b[PN];
    if (*OUTP) snprintf(b, PN, "%s", OUTP);
    else {
        char d[PN];
        snprintf(d, PN, "%s" SEP "recordings", proj());
        mkdirs(d);
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        char ts[32];
        strftime(ts, sizeof ts, "%Y%m%d-%H%M%S", tm);
        snprintf(b, PN, "%s" SEP "%s-%s%s", d, baseOf(proj()), ts, defExt());
    }
#ifndef _WIN32
    {
        char *dot = strrchr(b, '.');
        const char *sl = baseOf(b);
        if (!dot || dot < sl) dot = b + strlen(b);
        snprintf(dot, (size_t)(PN - (dot - b)), "%s", ".avi");
    }
#endif
    if (!uexists(b)) {
        snprintf(o, PN, "%s", b);
        return;
    }
    char *dot = strrchr(b, '.');
    const char *sl = baseOf(b);
    char ext[32] = "";
    if (dot && dot > sl) {
        snprintf(ext, sizeof ext, "%s", dot);
        *dot = 0;
    }
    for (int i = 2; i < 1000; i++) {
        snprintf(o, PN, "%s-%d%s", b, i, ext);
        if (!uexists(o)) return;
    }
}

/* ── 녹화 ── */
static void slot(const char *t) {
    if (JDH_HAS_GITAPI(H) && H->uStatusSlot) H->uStatusSlot(t);
}

static void readStatus(void) {
    char *s = readAll(STATF);
    if (!s) return;
    int f = 0;
    double g = 0;
    if (sscanf(s, "%d %lf", &f, &g) == 2) {
        FRAMES = f;
        GAMEMS = g;
        STARTEDREC = 1;
    }
    free(s);
}

static void showProgress(void) {
    char b[200];
    int sec = (int)(GAMEMS / 1000);
    if (!STARTEDREC) {
        snprintf(b, sizeof b, "%s", T("PREPARING"));
        slot(b);
        return;
    } /* 실행기 준비 (처음엔 컴파일) */
    snprintf(b, sizeof b, "%s %d:%02d · %d %s", STOPPED ? T("STOPPING") : T("RECORDING"), sec / 60, sec % 60, FRAMES,
             T("FRAMES"));
    slot(b);
}

static long long msNow(void) {
#ifdef _WIN32
    return (long long)GetTickCount64();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

static void tick(void *ud) {
    (void)ud;
    if (!SPAWN) return;
    readStatus();
    showProgress();
    if (STOPPED && msNow() - STOP_AT > 10000) {
        H->uSpawnKill(SPAWN);
    } /* 멈춤 파일을 10 초 안에 못 봤으면 끊음 */
}

static void done(int code, const char *out, void *ud) {
    (void)ud;
    readStatus();
    if (TIMER) {
        H->uTimerStop(TIMER);
        TIMER = 0;
    }
    SPAWN = 0;
    STOPPED = 0;
    slot("");
    uremove(STOPF);
    uremove(STATF);
    uremove(MACF);
    const char *line = out ? strstr(out, "● ") : NULL; /* 실행기의 「● 녹화를 마쳤습니다 — …」 */
    char msg[PN + 200];
    if (line) {
        const char *e = strchr(line, '\n');
        int n = e ? (int)(e - line) : (int)strlen(line);
        snprintf(msg, sizeof msg, "%.*s", n, line);
        H->uLog(msg);
    }
    if (EARLY) {
        H->uLog(T("STOPPED_EARLY"));
        EARLY = 0;
        return;
    }
    if (!line || code != 0) {
        snprintf(msg, sizeof msg, "⚠ %s (%d)", T("FAILED"), code);
        H->uLog(msg);
        if (out && *out) {
            const char *t = out + strlen(out);
            int nl = 0;
            while (t > out && nl < 8) {
                t--;
                if (*t == '\n') nl++;
            }
            H->uLog(t);
        }
    } else {
        snprintf(msg, sizeof msg, "%s %s", T("SAVED"), CUR);
        H->uStatus(msg);
    }
}

static void start(void) {
    if (SPAWN) return;
    if (!*proj()) {
        H->uLog(T("NO_PROJECT"));
        return;
    }
    const char *jdh = H->uJdhPath ? H->uJdhPath() : "";
    if (!jdh || !*jdh) {
        H->uLog(T("NO_JDH"));
        return;
    }
    const char *cd = H->uConfigDir ? H->uConfigDir() : "";
    char d[PN];
    snprintf(d, PN, "%s" SEP "recorder", cd && *cd ? cd : proj());
    mkdirs(d);
    snprintf(STOPF, PN, "%s" SEP "stop.txt", d);
    snprintf(STATF, PN, "%s" SEP "status.txt", d);
    snprintf(MACF, PN, "%s" SEP "macro.txt", d);
    uremove(STOPF);
    uremove(STATF);
    uremove(MACF);
    int haveMac = 0;
    if (MAC > 0) {
        MacKeysFn fn = (MacKeysFn)emuSym("emulator_macro_keys");
        int cap = 1 << 20;
        char *buf = (char *)malloc((size_t)cap);
        char err[400] = "";
        int n = fn && buf ? fn(MAC, buf, cap, err, sizeof err) : -3;
        if (n < 0) {
            char m[600];
            snprintf(m, sizeof m, "⚠ %s %d — %s", T("MAC_BAD"), MAC, *err ? err : T("MAC_NOEMU"));
            H->uLog(m);
            free(buf);
            return;
        }
        if (n > 0) {
            FILE *f = uopen(MACF, "wb");
            if (f) {
                fwrite(buf, 1, (size_t)n, f);
                fclose(f);
                haveMac = 1;
            }
        } else {
            char m[200];
            snprintf(m, sizeof m, "⚠ %s %d", T("MAC_EMPTY"), MAC);
            H->uLog(m);
        }
        free(buf);
    }
    nextOut(CUR);
    {
        char dd[PN];
        snprintf(dd, PN, "%s", CUR);
        char *s = (char *)baseOf(dd);
        if (s > dd) {
            s[-1] = 0;
            mkdirs(dd);
        }
    }
    char size[32] = "", fps[16], kb[16];
    snprintf(fps, sizeof fps, "%d", FPS[FPSI]);
    snprintf(kb, sizeof kb, "%d", KBPS[Q]);
    if (RESW[RES] > 0) snprintf(size, sizeof size, "%dx%d", RESW[RES], RESH[RES]);
    else if (RESW[RES] < 0) {
        int w = 0, h = 0;
        ResFn fn = (ResFn)emuSym("emulator_res");
        if (fn && fn(&w, &h)) snprintf(size, sizeof size, "%dx%d", w, h);
    }
    const char *av[32];
    int n = 0;
    av[n++] = jdh;
    av[n++] = "run";
    av[n++] = proj();
    av[n++] = "--hide";
    av[n++] = "--mute";
    if (*size) {
        av[n++] = "--size";
        av[n++] = size;
    }
    av[n++] = "--record";
    av[n++] = CUR;
    av[n++] = "--rec-fps";
    av[n++] = fps;
    av[n++] = "--rec-kbps";
    av[n++] = kb;
    if (haveMac) {
        av[n++] = "--rec-macro";
        av[n++] = MACF;
    }
    if (!SND) {
        av[n++] = "--rec-sound";
        av[n++] = "0";
    }
    av[n++] = "--rec-stop";
    av[n++] = STOPF;
    av[n++] = "--rec-status";
    av[n++] = STATF;
    av[n] = NULL;
    FRAMES = 0;
    GAMEMS = 0;
    STOPPED = 0;
    STARTEDREC = 0;
    EARLY = 0;
    SPAWN = H->uSpawn(av, proj(), done, NULL);
    if (!SPAWN) {
        H->uLog(T("SPAWN_FAIL"));
        return;
    }
    TIMER = H->uTimer(300, tick, NULL);
    char m[PN + 100];
    snprintf(m, sizeof m, "⏺ %s → %s", T("STARTED"), CUR);
    H->uLog(m);
    showProgress();
}

static void stop(void) {
    if (!SPAWN || STOPPED) return;
    /* 녹화 시작 전 (실행기 준비 중) = 바로 끊음 · 남는 파일 없음 */
    readStatus();
    if (!STARTEDREC) {
        EARLY = 1;
        H->uSpawnKill(SPAWN);
        return;
    }
    FILE *f = uopen(STOPF, "wb");
    if (f) {
        fputs("stop\n", f);
        fclose(f);
    }
    STOPPED = 1;
    STOP_AT = msNow();
    showProgress();
}

/* ── 메뉴 ── */
static void pickOut(const char *p, void *ud) {
    (void)ud;
    if (!p || !*p) return;
    snprintf(OUTP, PN, "%s", p);
    char *dot = strrchr(OUTP, '.');
    if (!dot || dot < baseOf(OUTP)) strncat(OUTP, defExt(), PN - strlen(OUTP) - 1);
    cfgSave();
}

static void mainPick(int i, void *ud) {
    /* 한 메뉴 · 하위 메뉴는 옆에 붙어 펼침 (줄 앞 탭) — 번호 = 고를 수 있는 줄 순서:
     * 0 녹화 · 매크로 (NMAC+1) · 해상도 (NRES) · 화질 (NQ) · fps (NFPS) · 저장 위치 · 기본 위치로 · 소리 (켜고 끔) */
    (void)ud;
    if (i < 0) return;
    if (i == 0) {
        if (SPAWN) stop();
        else start();
        return;
    }
    i--;
    if (i <= NMAC) {
        MAC = i;
        cfgSave();
        return;
    }
    i -= NMAC + 1;
    if (i < NRES) {
        RES = i;
        cfgSave();
        return;
    }
    i -= NRES;
    if (i < NQ) {
        Q = i;
        cfgSave();
        return;
    }
    i -= NQ;
    if (i < NFPS) {
        FPSI = i;
        cfgSave();
        return;
    }
    i -= NFPS;
    if (i == 0)
        H->uPickFile(1, T("PICK_TITLE"),
#ifdef _WIN32
                     "*.mp4;*.avi",
#else
                     "*.avi",
#endif
                     pickOut, NULL);
    else if (i == 1) {
        OUTP[0] = 0;
        cfgSave();
    } else if (i == 2) {
        SND = !SND;
        cfgSave();
    }
}

static void onButton(void *ud) {
    (void)ud;
    cfgLoad();
    char b[8000], l[300], t[1400];
    int n = 0;
#define ADD(s) n += snprintf(b + n, sizeof b - (size_t)n, "%s%s", n ? "\n" : "", s)
    if (SPAWN) {
        int sec = (int)(GAMEMS / 1000);
        snprintf(t, sizeof t, "■ %s  (%d:%02d)", T("STOP"), sec / 60, sec % 60);
    } else snprintf(t, sizeof t, "● %s", T("RECORD"));
    ADD(t);
    ADD("-");
    macLabel(MAC, l, sizeof l);
    snprintf(t, sizeof t, "%s: %s", T("MAC"), l);
    ADD(t);
    for (int k = 0; k <= NMAC; k++) {
        macLabel(k, l, sizeof l);
        snprintf(t, sizeof t, "\t%s%s", k == MAC ? "✓ " : "", l);
        ADD(t);
    }
    resLabel(RES, l, sizeof l);
    snprintf(t, sizeof t, "%s: %s", T("RES"), l);
    ADD(t);
    for (int i = 0; i < NRES; i++) {
        resLabel(i, l, sizeof l);
        snprintf(t, sizeof t, "\t%s%s", i == RES ? "✓ " : "", l);
        ADD(t);
    }
    snprintf(t, sizeof t, "%s: %s", T("QUALITY"), qLabel(Q));
    ADD(t);
    for (int i = 0; i < NQ; i++) {
        snprintf(t, sizeof t, "\t%s%s (%d kbps)", i == Q ? "✓ " : "", qLabel(i), KBPS[i]);
        ADD(t);
    }
    snprintf(t, sizeof t, "fps: %d", FPS[FPSI]);
    ADD(t);
    for (int i = 0; i < NFPS; i++) {
        snprintf(t, sizeof t, "\t%s%d fps", i == FPSI ? "✓ " : "", FPS[i]);
        ADD(t);
    }
    ADD("-");
    snprintf(t, sizeof t, "%s: %s", T("OUTPUT"), *OUTP ? OUTP : T("OUT_DEF"));
    ADD(t);
    ADD(T("OUT_RESET"));
    ADD("-");
    snprintf(t, sizeof t, "%s%s", SND ? "✓ " : "", T("SOUND"));
    ADD(t);
#undef ADD
    H->uMenu(b, mainPick, NULL);
}

static void onEvent(int ev, const char *arg, void *ud) {
    (void)arg;
    (void)ud;
    if (ev == JDH_EV_PROJECT) {
        if (SPAWN) stop();
        cfgLoad();
    } else if (ev == JDH_EV_CLOSE) {
        if (SPAWN) {
            stop();
            H->uSpawnKill(SPAWN);
            SPAWN = 0;
        }
    }
}

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    H = h;
    if (!JDH_HAS_PORTABLE(h) || !h->uButton || !h->uMenu || !h->uSpawn || !h->uTimer) return 0;
    h->uButton("⏺", "Recorder", onButton, NULL);
    if (h->uOn) h->uOn(onEvent, NULL);
    cfgLoad();
    return 1;
}

JDH_PLUGIN void jdh_plugin_stop(void) {
    if (SPAWN && H) {
        stop();
        H->uSpawnKill(SPAWN);
        SPAWN = 0;
    }
}
