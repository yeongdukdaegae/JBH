/* tests/discord_host.c — Discord RPC 플러그인 시험용 가짜 Dev. (리눅스)
 *   discord.so (Windows = discord.dll) 를 불러 JdhHost (OS 공통 칸) 를 넘기고, 표준 입력의 줄대로 사건을 보냄:
 *     proj <경로> · file <경로 (\n = 줄바꿈)> · notab · opt <키> <0|1> · run · runend · sleep <ms> · close
 *   tests/discord_rpc.py 가 가짜 디스코드 IPC 서버와 함께 돌림 */
#include "jdh_plugin.h"
#include <time.h>
#ifdef _WIN32   /* Windows: discord.dll (LoadLibrary) · 리눅스: discord.so (dlopen) */
#define dlopen(p, f) ((void *)LoadLibraryA(p))
#define dlsym(h, n) ((void *)GetProcAddress((HMODULE)(h), n))
static const char *dlerror(void) { static char b[32]; snprintf(b, sizeof b, "error %lu", (unsigned long)GetLastError()); return b; }
static void msleep(int ms) { Sleep((DWORD)ms); }
#else
#include <dlfcn.h>
static void msleep(int ms) { struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000L}; nanosleep(&t, NULL); }
#endif
static char FILE_[1024], PROJ_[1024]; static JdhEvFnU EVF; static void *EVU;
static struct { char k[64]; int v; } OPT[8]; static int NOPT;
static const char *uFile(void) { return FILE_; }
static const char *uProject(void) { return PROJ_; }
static void uOn(JdhEvFnU f, void *u) { EVF = f; EVU = u; }
static int uOptGet(const char *k) { for (int i = 0; i < NOPT; i++) if (!strcmp(OPT[i].k, k)) return OPT[i].v; return 0; }
static int uOption(const char *k, const char *label, int def) { (void)label; for (int i = 0; i < NOPT; i++) if (!strcmp(OPT[i].k, k)) return OPT[i].v; snprintf(OPT[NOPT].k, 64, "%s", k); OPT[NOPT].v = def; NOPT++; return def; }
static const char *uTr(const char *id, const char *key) { (void)id; return !strcmp(key, "CARD_IDLE") ? "Idle" : key; }
static void uLog(const char *t) { fprintf(stderr, "[log] %s\n", t); }
static void unesc(char *s) { char *o = s; for (char *p = s; *p; p++) { if (p[0] == '\\' && p[1] == 'n') { *o++ = '\n'; p++; } else if (p[0] == '\\' && p[1] == 't') { *o++ = '\t'; p++; } else *o++ = *p; } *o = 0; }
int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: discord_host <discord.so>\n"); return 2; }
    void *so = dlopen(argv[1], RTLD_NOW); if (!so) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 2; }
    int (*init)(const JdhHost *) = (int (*)(const JdhHost *))dlsym(so, "jdh_plugin_init"); void (*stop)(void) = (void (*)(void))dlsym(so, "jdh_plugin_stop");
    static JdhHost h; h.api = 2; h.version = L"0.10.2";
    h.uFile = uFile; h.uProject = uProject; h.uOn = uOn; h.uOptGet = uOptGet; h.uOption = uOption; h.uTr = uTr; h.uLog = uLog;
    if (!init || !init(&h)) { fprintf(stderr, "init failed\n"); return 3; }
    char line[2048];
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\r\n")] = 0; char *a = strchr(line, ' '); if (a) *a++ = 0; else a = line + strlen(line);
        if (!strcmp(line, "proj")) { snprintf(PROJ_, sizeof PROJ_, "%s", a); EVF(JDH_EV_PROJECT, PROJ_, EVU); }
        else if (!strcmp(line, "file")) { unesc(a); snprintf(FILE_, sizeof FILE_, "%s", a); EVF(JDH_EV_TAB, FILE_, EVU); }
        else if (!strcmp(line, "notab")) { FILE_[0] = 0; EVF(JDH_EV_TAB, "", EVU); }
        else if (!strcmp(line, "opt")) { char k[64]; int v = 0; if (sscanf(a, "%63s %d", k, &v) == 2) { for (int i = 0; i < NOPT; i++) if (!strcmp(OPT[i].k, k)) OPT[i].v = v; EVF(JDH_EV_OPTION, k, EVU); } }
        else if (!strcmp(line, "run")) EVF(JDH_EV_RUN, PROJ_, EVU);
        else if (!strcmp(line, "runend")) EVF(JDH_EV_RUNEND, "0", EVU);
        else if (!strcmp(line, "sleep")) msleep(atoi(a));
        else if (!strcmp(line, "close")) { EVF(JDH_EV_CLOSE, "", EVU); if (stop) stop(); printf("host done\n"); fflush(stdout); return 0; }
    }
    if (stop) stop();
    return 0;
}
