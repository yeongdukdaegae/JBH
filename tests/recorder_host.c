/* tests/recorder_host.c — Recorder 플러그인 시험용 가짜 Dev. (리눅스)
 *   recorder.so 를 불러 JdhHost (OS 공통 칸) 를 넘기고, 표준 입력의 줄대로:
 *     proj <경로> · picks <n n …> (다음 메뉴들에서 고를 번호 차례) · file <경로> (다음 파일 고르기 창의 답) · click (도구 막대 단추)
 *     sleep <ms> (그동안 타이머 · 실행 끝남을 처리) · wait <ms> (녹화 실행이 끝날 때까지 · 최대 ms) · close
 *   uPlugin("emulator") = 이 프로그램 자신 · emulator_macro_keys / name / res = 가짜 (매크로 1 = "300 d right" · "1300 u right")
 *   uSpawn = fork + exec (출력 모음) · tests/recorder.py 가 돌림 */
#include "jdh_plugin.h"
#include <time.h>
#include <dlfcn.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
static char PROJ_[1024], CFG_[1024], JDH_[1024], PICKF[1024]; static JdhEvFnU EVF; static void *EVU;
static JdhCmdFn BTN; static void *BTNU; static int PICKS[32], NP, PI_;
static JdhCmdFn TMF; static void *TMU; static int TMON;
static pid_t CH; static int CHFD = -1; static JdhSpawnFn SPF; static void *SPU; static char *OUTB; static size_t OUTN;
static long long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static const char *uProject(void) { return PROJ_; }
static const char *uConfigDir(void) { return CFG_; }
static const char *uJdhPath(void) { return JDH_; }
static void uOn(JdhEvFnU f, void *u) { EVF = f; EVU = u; }
static const char *uTr(const char *id, const char *key) { (void)id; return key; }
static void uLog(const char *t) { printf("[log] %s\n", t); fflush(stdout); }
static void uStatus(const char *t) { printf("[status] %s\n", t); fflush(stdout); }
static void uStatusSlot(const char *t) { printf("[slot] %s\n", t); fflush(stdout); }
static int uButton(const char *icon, const char *tip, JdhCmdFn fn, void *ud) { printf("[button] %s %s\n", icon, tip); BTN = fn; BTNU = ud; return 1; }
static void uMenu(const char *items, JdhPickFn fn, void *ud) {
    printf("[menu]\n%s\n[/menu]\n", items); fflush(stdout);
    int k = PI_ < NP ? PICKS[PI_++] : -1; printf("[pick] %d\n", k); fflush(stdout); fn(k, ud);
}
static void uPickFile(int save, const char *title, const char *pat, JdhAskFn fn, void *ud) { (void)save; printf("[pickfile] %s %s -> %s\n", title, pat ? pat : "", PICKF); fn(*PICKF ? PICKF : NULL, ud); }
static int uTimer(int m, JdhCmdFn fn, void *ud) { (void)m; TMF = fn; TMU = ud; TMON = 1; return 7; }
static void uTimerStop(int id) { (void)id; TMON = 0; }
static int uSpawn(const char *const *argv, const char *cwd, JdhSpawnFn fn, void *ud) {
    printf("[spawn]"); for (int i = 0; argv[i]; i++) printf(" %s", argv[i]); printf("\n"); fflush(stdout);
    int p[2]; if (pipe(p)) return 0;
    CH = fork(); if (CH < 0) return 0;
    if (CH == 0) { setpgid(0, 0); dup2(p[1], 1); dup2(p[1], 2); close(p[0]); if (cwd && *cwd && chdir(cwd)) _exit(127); execv(argv[0], (char *const *)argv); _exit(127); }
    close(p[1]); CHFD = p[0]; fcntl(CHFD, F_SETFL, O_NONBLOCK); SPF = fn; SPU = ud; free(OUTB); OUTB = NULL; OUTN = 0; return 5;
}
static void uSpawnKill(int id) { (void)id; if (CH > 0) { printf("[kill]\n"); kill(-CH, SIGKILL); } }
/* 가짜 Emulator */
int emulator_macro_keys(int k, char *out, int cap, char *err, int en) { (void)err; (void)en; if (k != 1) return 0; const char *s = "300 d right\n1300 u right\n"; int n = (int)strlen(s); if (n + 1 > cap) return -2; memcpy(out, s, (size_t)n + 1); return n; }
void emulator_macro_name(int k, char *out, int cap) { snprintf(out, (size_t)cap, k == 1 ? "right walk" : ""); }
int emulator_res(int *w, int *h) { *w = 640; *h = 360; return 1; }
static void *uPlugin(const char *id) { return !strcmp(id, "emulator") ? dlopen(NULL, RTLD_NOW) : NULL; }
static void *uSym(void *m, const char *n) { return dlsym(m, n); }
static void pump(void) {
    if (CHFD >= 0) {
        char b[4096]; ssize_t r;
        while ((r = read(CHFD, b, sizeof b)) > 0) { OUTB = (char *)realloc(OUTB, OUTN + (size_t)r + 1); memcpy(OUTB + OUTN, b, (size_t)r); OUTN += (size_t)r; OUTB[OUTN] = 0; }
        int st; if (waitpid(CH, &st, WNOHANG) == CH) {
            while ((r = read(CHFD, b, sizeof b)) > 0) { OUTB = (char *)realloc(OUTB, OUTN + (size_t)r + 1); memcpy(OUTB + OUTN, b, (size_t)r); OUTN += (size_t)r; OUTB[OUTN] = 0; }
            close(CHFD); CHFD = -1; CH = 0; int code = WIFEXITED(st) ? WEXITSTATUS(st) : -2;
            printf("[done] %d\n", code); fflush(stdout); SPF(code, OUTB ? OUTB : "", SPU);
        }
    }
    if (TMON && TMF) TMF(TMU);
}
int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: recorder_host <recorder.so> <jdh> <configdir>\n"); return 2; }
    snprintf(JDH_, sizeof JDH_, "%s", argv[2]); snprintf(CFG_, sizeof CFG_, "%s", argv[3]);
    void *so = dlopen(argv[1], RTLD_NOW); if (!so) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 2; }
    int (*init)(const JdhHost *) = (int (*)(const JdhHost *))dlsym(so, "jdh_plugin_init"); void (*stop)(void) = (void (*)(void))dlsym(so, "jdh_plugin_stop");
    static JdhHost h; h.api = 2; h.version = L"0.10.2";
    h.uProject = uProject; h.uOn = uOn; h.uTr = uTr; h.uLog = uLog; h.uStatus = uStatus; h.uStatusSlot = uStatusSlot; h.uButton = uButton; h.uMenu = uMenu;
    h.uPickFile = uPickFile; h.uTimer = uTimer; h.uTimerStop = uTimerStop; h.uSpawn = uSpawn; h.uSpawnKill = uSpawnKill; h.uJdhPath = uJdhPath; h.uConfigDir = uConfigDir;
    h.uPlugin = uPlugin; h.uSym = uSym;
    if (!init || !init(&h)) { fprintf(stderr, "init failed\n"); return 3; }
    char line[2048];
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\r\n")] = 0; char *a = strchr(line, ' '); if (a) *a++ = 0; else a = line + strlen(line);
        if (!strcmp(line, "proj")) { snprintf(PROJ_, sizeof PROJ_, "%s", a); EVF(JDH_EV_PROJECT, PROJ_, EVU); }
        else if (!strcmp(line, "picks")) { NP = 0; PI_ = 0; for (char *t = strtok(a, " "); t && NP < 32; t = strtok(NULL, " ")) PICKS[NP++] = atoi(t); }
        else if (!strcmp(line, "file")) snprintf(PICKF, sizeof PICKF, "%s", a);
        else if (!strcmp(line, "click")) { if (BTN) BTN(BTNU); }
        else if (!strcmp(line, "sleep")) { long long e = ms() + atoi(a); while (ms() < e) { pump(); usleep(20000); } }
        else if (!strcmp(line, "wait")) { long long e = ms() + atoi(a); while (ms() < e && (CHFD >= 0)) { pump(); usleep(20000); } pump(); if (CHFD >= 0) { printf("[timeout]\n"); fflush(stdout); } }
        else if (!strcmp(line, "close")) { EVF(JDH_EV_CLOSE, "", EVU); if (stop) stop(); printf("host done\n"); fflush(stdout); return 0; }
    }
    if (stop) stop();
    return 0;
}
