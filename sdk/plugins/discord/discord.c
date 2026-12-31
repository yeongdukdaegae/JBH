/* Discord RPC — JawBreaker Dev. 디스코드 상태 표시 (Rich Presence) 공식 플러그인
 *
 *   디스코드 프로필의 활동 카드:  JawBreaker / Editing main.jb / In MyGame · 큰 아이콘 = 편집 중인 파일의 언어 · 경과
 *     시간 = 프로젝트를 연 때부터
 *   PC 에 켜진 디스코드 앱과 로컬 IPC 로만 주고받음 (인터넷 · 디스코드 SDK · 토큰 없음)
 *     Windows = 이름 있는 파이프 \\.\pipe\discord-ipc-0 ~ 9 · 리눅스 · 맥 = $XDG_RUNTIME_DIR · $TMPDIR · /tmp 아래
 *       discord-ipc-0 ~ 9 유닉스 소켓
 *     프레임 = [opcode u32 LE][길이 u32 LE][JSON UTF-8] · 0 HANDSHAKE · 1 FRAME · 2 CLOSE · 3 PING · 4 PONG
 *   OS 공통 칸 (u* · 0.10.1) 만 써서 같은 소스가 Windows (discord.dll) · 리눅스 (discord.so) Dev. 에서 돎
 *
 *   스레드: Dev. API (H->…) 는 UI 스레드 (사건) 에서만 부름 → 「보여 줄 상태」 (글 몇 개) 만 잠금 아래 넘김 → IPC
 *     스레드가 연결 · 보냄 · 다시 연결
 *     디스코드가 꺼져 있으면 조용히 15 초마다 다시 시도 · 바뀔 때만 · 최소 4 초 간격으로 보냄 (디스코드 빈도 제한 =
 *       20 초에 5 번) · 마지막 상태가 이김
 *
 *   앱 id = 아래 DRPC_APP_ID 한 곳 (공식 id 가 정해지면 여기만 바꿈) · 시험 · 직접 만든 앱 = 환경 변수
 *     JDH_DISCORD_APP_ID 가 먼저
 *   디스코드 개발자 포털 설정은 README.md
 */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* pthread_tryjoin_np (glibc) — 없으면 새 gcc 가 오류로 멈춤 */
#endif
#include "jdh_plugin.h"
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#endif

#define DRPC_APP_ID \
    "1581695457908883488" /* ★ 공식 디스코드 앱 (이름 JawBreaker) 의 Application ID — 바꿀 때는 여기만 */
#define DRPC_RETRY_MS 15000 /* 디스코드가 없을 때 다시 시도하는 간격 */
#define DRPC_MIN_GAP_MS 4000 /* SET_ACTIVITY 사이 최소 간격 (20 초에 5 번 제한 안쪽) */

static const JdhHost *H;

static const char *T(const char *k) { return jdhTrU(H, "discord", k); }

/* ── 보여 줄 상태 (UI 스레드가 쓰고 IPC 스레드가 읽음 · 잠금 아래) ── */
typedef struct {
    int clear;
    char details[160], state[160], large[24], largeText[64];
    long long start;
} Act;

static Act WANT;
static unsigned WANT_VER;
static int QUIT;
#ifdef _WIN32
static CRITICAL_SECTION LK;
static HANDLE TH;
#define LOCK() EnterCriticalSection(&LK)
#define UNLOCK() LeaveCriticalSection(&LK)

static long long nowMs(void) { return (long long)GetTickCount64(); }

static void sleepMs(int ms) { Sleep((DWORD)ms); }

static unsigned long myPid(void) { return (unsigned long)GetCurrentProcessId(); }
#else
static pthread_mutex_t LK = PTHREAD_MUTEX_INITIALIZER;
static pthread_t TH;
static int THon;
#define LOCK() pthread_mutex_lock(&LK)
#define UNLOCK() pthread_mutex_unlock(&LK)

static long long nowMs(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void sleepMs(int ms) {
    struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&t, NULL);
}

static unsigned long myPid(void) { return (unsigned long)getpid(); }
#endif

/* ── UI 쪽: 지금 Dev. 의 모습 → 보여 줄 상태 ── */
static char PROJ[512];
static long long PROJ_T;
static int RUNNING;

static const char *baseOf(const char *p) {
    const char *b = p;
    for (const char *q = p; *q; q++)
        if (*q == '/' || *q == '\\') b = q + 1;
    return b;
}

typedef struct {
    const char *ext, *key, *name;
} Lang;

/* 확장자 → 포털에 올린 그림 키 · 마우스를 올리면 보일 언어 이름 (그림이 없는 언어 = jaw 그림 · 이름은 그 언어) */
static const Lang LANGS[] = {{".jb", "jb", "Jawbreaker"},
                             {".jbl", "jb", "Jawbreaker"},
                             {".jbs", "jbs", "Jawbreaker"},
                             {".c", "c", "C"},
                             {".h", "c", "C"},
                             {".cpp", "cpp", "C++"},
                             {".hpp", "cpp", "C++"},
                             {".cc", "cpp", "C++"},
                             {".cxx", "cpp", "C++"},
                             {".hh", "cpp", "C++"},
                             {".py", "jaw", "Python"},
                             {".js", "jaw", "JavaScript"},
                             {".mjs", "jaw", "JavaScript"},
                             {".ts", "jaw", "TypeScript"},
                             {".json", "jaw", "JSON"},
                             {".md", "jaw", "Markdown"},
                             {".txt", "jaw", "Text"},
                             {".bat", "jaw", "Batch"},
                             {".cmd", "jaw", "Batch"},
                             {".cs", "jaw", "C#"},
                             {".php", "jaw", "PHP"},
                             {".html", "jaw", "HTML"},
                             {".css", "jaw", "CSS"},
                             {NULL, NULL, NULL}};

static const Lang *langOf(const char *file) {
    const char *b = baseOf(file), *dot = strrchr(b, '.');
    if (!dot) return NULL;
    char e[16];
    size_t n = strlen(dot);
    if (n >= sizeof e) return NULL;
    for (size_t i = 0; i <= n; i++) e[i] = (char)(dot[i] >= 'A' && dot[i] <= 'Z' ? dot[i] + 32 : dot[i]);
    for (int i = 0; LANGS[i].ext; i++)
        if (!strcmp(LANGS[i].ext, e)) return &LANGS[i];
    return NULL;
}

static int opt(const char *k) { return H->uOptGet ? H->uOptGet(k) : 1; }

static void push(void) { /* 지금 모습을 계산해 넘김 (UI 스레드) */
    Act a;
    memset(&a, 0, sizeof a);
    if (!opt("discord.on")) a.clear = 1;
    else {
        const char *f = H->uFile ? H->uFile() : "";
        if (!f) f = "";
        const Lang *L = *f ? langOf(f) : NULL;
        int showF = opt("discord.file"), showP = opt("discord.project");
        const char *pn = PROJ[0] ? baseOf(PROJ) : "";
        snprintf(a.large, sizeof a.large, "%s", L ? L->key : "jaw");
        snprintf(a.largeText, sizeof a.largeText, "%s", L ? L->name : "JawBreaker");
        if (!PROJ[0]) {
            snprintf(a.details, sizeof a.details, "%s", T("CARD_IDLE"));
            a.start = 0;
        } else {
            if (RUNNING) {
                if (showP) snprintf(a.details, sizeof a.details, "Running %s", pn);
                else snprintf(a.details, sizeof a.details, "Running a project");
            } else if (*f) {
                if (showF) snprintf(a.details, sizeof a.details, "Editing %s", baseOf(f));
                else snprintf(a.details, sizeof a.details, "Editing a %s file", L ? L->name : "text");
            } else snprintf(a.details, sizeof a.details, "Idle");
            if (showP) snprintf(a.state, sizeof a.state, "In %s", pn);
            else snprintf(a.state, sizeof a.state, "In a project");
            a.start = PROJ_T;
        }
    }
    LOCK();
    if (memcmp(&a, &WANT, sizeof a)) {
        WANT = a;
        WANT_VER++;
    }
    UNLOCK();
}

/* ── JSON (짧은 것만 · 직접) ── */
typedef struct {
    char *p;
    size_t n, cap;
} Buf;

static void bput(Buf *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) {
        size_t c = b->cap ? b->cap * 2 : 512;
        while (c < b->n + n + 1) c *= 2;
        char *q = (char *)realloc(b->p, c);
        if (!q) return;
        b->p = q;
        b->cap = c;
    }
    memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = 0;
}

static void bstr(Buf *b, const char *s) { bput(b, s, strlen(s)); }

static size_t u8cut(const char *s, size_t max) { /* max 바이트 안에서 UTF-8 글자 경계 */
    size_t n = strlen(s);
    if (n <= max) return n;
    n = max;
    while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    return n;
}

static void bjstr(
    Buf *b, const char *s,
    size_t max) { /* "…" — 따옴표 · 역슬래시 · 제어 문자 이스케이프 · 디스코드 글 길이 (128) 안으로 자름 */
    size_t n = u8cut(s, max);
    bput(b, "\"", 1);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        char e[8];
        if (c == '"') bput(b, "\\\"", 2);
        else if (c == '\\') bput(b, "\\\\", 2);
        else if (c == '\n') bput(b, "\\n", 2);
        else if (c == '\r') bput(b, "\\r", 2);
        else if (c == '\t') bput(b, "\\t", 2);
        else if (c < 0x20 || c == 0x7F) {
            snprintf(e, sizeof e, "\\u%04x", c);
            bput(b, e, 6);
        } else bput(b, (const char *)&s[i], 1);
    }
    bput(b, "\"", 1);
}

static unsigned NONCE;

static char *activityJson(const Act *a) {
    Buf b = {0};
    char t[96];
    bstr(&b, "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":");
    snprintf(t, sizeof t, "%lu", myPid());
    bstr(&b, t);
    if (a->clear) bstr(&b, ",\"activity\":null");
    else {
        bstr(&b, ",\"activity\":{\"details\":");
        bjstr(&b, a->details, 128);
        if (a->state[0]) {
            bstr(&b, ",\"state\":");
            bjstr(&b, a->state, 128);
        }
        if (a->start) {
            snprintf(t, sizeof t, ",\"timestamps\":{\"start\":%lld}", a->start);
            bstr(&b, t);
        }
        bstr(&b, ",\"assets\":{\"large_image\":");
        bjstr(&b, a->large, 32);
        bstr(&b, ",\"large_text\":");
        bjstr(&b, a->largeText, 128);
        bstr(&b, "}");
        bstr(&b, ",\"instance\":false}");
    }
    snprintf(t, sizeof t, "},\"nonce\":\"jaw-%u-%lu\"}", ++NONCE, myPid());
    bstr(&b, t);
    return b.p;
}

/* ── IPC (IPC 스레드만) ── */
#ifdef _WIN32
static HANDLE PIPE = INVALID_HANDLE_VALUE;

static int ipcOpen(void) {
    for (int i = 0; i < 10; i++) {
        wchar_t nm[64];
        _snwprintf(nm, 64, L"\\\\.\\pipe\\discord-ipc-%d", i);
        nm[63] = 0;
        HANDLE p = CreateFileW(nm, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (p != INVALID_HANDLE_VALUE) {
            PIPE = p;
            return 1;
        }
    }
    return 0;
}

static void ipcClose(void) {
    if (PIPE != INVALID_HANDLE_VALUE) {
        CloseHandle(PIPE);
        PIPE = INVALID_HANDLE_VALUE;
    }
}

static int ipcWrite(const void *p, size_t n) {
    DWORD w = 0;
    const char *c = (const char *)p;
    while (n) {
        if (!WriteFile(PIPE, c, (DWORD)n, &w, NULL) || !w) return 0;
        c += w;
        n -= w;
    }
    return 1;
}

static int ipcAvail(void) {
    DWORD av = 0;
    if (!PeekNamedPipe(PIPE, NULL, 0, NULL, &av, NULL)) return -1;
    return (int)av;
}

static int ipcRead(void *p, size_t n) {
    DWORD r = 0;
    char *c = (char *)p;
    while (n) {
        if (!ReadFile(PIPE, c, (DWORD)n, &r, NULL) || !r) return 0;
        c += r;
        n -= r;
    }
    return 1;
}

#define IPC_ON (PIPE != INVALID_HANDLE_VALUE)
#else
static int SOCK = -1;

static int ipcOpen(void) {
    const char *dirs[4] = {getenv("XDG_RUNTIME_DIR"), getenv("TMPDIR"), getenv("TMP"), "/tmp"};
    for (int d = 0; d < 4; d++) {
        if (!dirs[d] || !*dirs[d]) continue;
        for (int i = 0; i < 10; i++) {
            struct sockaddr_un a;
            memset(&a, 0, sizeof a);
            a.sun_family = AF_UNIX;
            if (snprintf(a.sun_path, sizeof a.sun_path, "%s/discord-ipc-%d", dirs[d], i) >= (int)sizeof a.sun_path)
                continue;
            int s = socket(AF_UNIX, SOCK_STREAM, 0);
            if (s < 0) return 0;
            if (connect(s, (struct sockaddr *)&a, sizeof a) == 0) {
                SOCK = s;
                return 1;
            }
            close(s);
        }
    }
    return 0;
}

static void ipcClose(void) {
    if (SOCK >= 0) {
        close(SOCK);
        SOCK = -1;
    }
}

static int ipcWrite(const void *p, size_t n) {
    const char *c = (const char *)p;
    while (n) {
        ssize_t w = send(SOCK, c, n, MSG_NOSIGNAL);
        if (w <= 0) {
            if (w < 0 && errno == EINTR) continue;
            return 0;
        }
        c += w;
        n -= (size_t)w;
    }
    return 1;
}

static int ipcAvail(void) {
    struct pollfd q = {SOCK, POLLIN, 0};
    int r = poll(&q, 1, 0);
    if (r < 0) return -1;
    if (r == 0) return 0;
    if (q.revents & (POLLERR | POLLHUP | POLLNVAL)) return (q.revents & POLLIN) ? 1 : -1;
    return 1;
}

static int ipcRead(void *p, size_t n) {
    char *c = (char *)p;
    while (n) {
        ssize_t r = recv(SOCK, c, n, 0);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            return 0;
        }
        c += r;
        n -= (size_t)r;
    }
    return 1;
}

#define IPC_ON (SOCK >= 0)
#endif
static int frameSend(unsigned op, const char *json) {
    size_t n = strlen(json);
    unsigned char h[8] = {(unsigned char)op,         (unsigned char)(op >> 8), (unsigned char)(op >> 16),
                          (unsigned char)(op >> 24), (unsigned char)n,         (unsigned char)(n >> 8),
                          (unsigned char)(n >> 16),  (unsigned char)(n >> 24)};
    return ipcWrite(h, 8) && ipcWrite(json, n);
}

/* 들어온 프레임을 모두 읽음 · 0 = 끊김 (닫힘 프레임 · 오류) · PING 에는 PONG */
static int drain(void) {
    for (;;) {
        int av = ipcAvail();
        if (av < 0) return 0;
        if (av == 0) return 1;
        unsigned char h[8];
        if (!ipcRead(h, 8)) return 0;
        unsigned op = h[0] | h[1] << 8 | h[2] << 16 | (unsigned)h[3] << 24,
                 n = h[4] | h[5] << 8 | h[6] << 16 | (unsigned)h[7] << 24;
        if (n > (1u << 20)) return 0;
        char *b = (char *)malloc(n + 1);
        if (!b) return 0;
        if (n && !ipcRead(b, n)) {
            free(b);
            return 0;
        }
        b[n] = 0;
        if (op == 3) {
            int ok = frameSend(4, b);
            free(b);
            if (!ok) return 0;
            continue;
        } /* PING → PONG (같은 내용) */
        free(b);
        if (op == 2) return 0; /* CLOSE (앱 id 가 틀림 등) */
    }
}

static int handshake(void) {
    const char *id = getenv("JDH_DISCORD_APP_ID");
    if (!id || !*id) id = DRPC_APP_ID;
    Buf b = {0};
    bstr(&b, "{\"v\":1,\"client_id\":");
    bjstr(&b, id, 32);
    bstr(&b, "}");
    int ok = b.p && frameSend(0, b.p);
    free(b.p);
    if (!ok) return 0;
    long long t0 = nowMs(); /* READY (또는 CLOSE) 를 3 초까지 기다림 */
    while (nowMs() - t0 < 3000) {
        int av = ipcAvail();
        if (av < 0) return 0;
        if (av > 0) {
            unsigned char h[8];
            if (!ipcRead(h, 8)) return 0;
            unsigned op = h[0], n = h[4] | h[5] << 8 | h[6] << 16 | (unsigned)h[7] << 24;
            if (n > (1u << 20)) return 0;
            char *p = (char *)malloc(n + 1);
            if (!p) return 0;
            if (n && !ipcRead(p, n)) {
                free(p);
                return 0;
            }
            free(p);
            return op == 1;
        }
        sleepMs(20);
    }
    return 0;
}
#ifdef _WIN32
static DWORD WINAPI worker(LPVOID u)
#else
static void *worker(void *u)
#endif
{
    (void)u;
    unsigned sent = 0;
    int haveSent = 0;
    long long lastTry = -DRPC_RETRY_MS, lastSend = -DRPC_MIN_GAP_MS;
    for (;;) {
        LOCK();
        int quit = QUIT;
        Act a = WANT;
        unsigned ver = WANT_VER;
        UNLOCK();
        if (quit) { /* 닫을 때: 상태를 지우고 연결을 닫음 */
            if (IPC_ON && haveSent) {
                Act c;
                memset(&c, 0, sizeof c);
                c.clear = 1;
                char *j = activityJson(&c);
                if (j) frameSend(1, j);
                free(j);
                drain();
            }
            ipcClose();
            break;
        }
        if (!IPC_ON) {
            if (a.clear && !haveSent) {
                sleepMs(250);
                continue;
            } /* 보여 줄 것이 없으면 붙지 않음 */
            if (nowMs() - lastTry >= DRPC_RETRY_MS) {
                lastTry = nowMs();
                if (ipcOpen()) {
                    if (handshake()) {
                        sent = ver - 1;
                        haveSent = 0;
                        lastSend = -DRPC_MIN_GAP_MS;
                    } else ipcClose();
                }
            }
            if (!IPC_ON) {
                sleepMs(250);
                continue;
            }
        }
        if (!drain()) {
            ipcClose();
            lastTry = nowMs();
            continue;
        } /* 디스코드가 닫힘 → 15 초 뒤 다시 */
        if (ver != sent && nowMs() - lastSend >= DRPC_MIN_GAP_MS) {
            char *j = activityJson(&a);
            int ok = j && frameSend(1, j);
            free(j);
            if (!ok) {
                ipcClose();
                lastTry = nowMs();
                continue;
            }
            sent = ver;
            haveSent = !a.clear;
            lastSend = nowMs();
        }
        sleepMs(100);
    }
#ifdef _WIN32
    return 0;
#else
    return NULL;
#endif
}

/* ── 사건 (UI 스레드) ── */
static void onEvent(int ev, const char *arg, void *ud) {
    (void)ud;
    if (ev == JDH_EV_PROJECT) {
        const char *p = arg && *arg ? arg : (H->uProject ? H->uProject() : "");
        if (!p) p = "";
        if (strcmp(p, PROJ)) {
            snprintf(PROJ, sizeof PROJ, "%s", p);
            PROJ_T = (long long)time(NULL);
        }
        RUNNING = 0;
    } else if (ev == JDH_EV_RUN) RUNNING = 1;
    else if (ev == JDH_EV_RUNEND) RUNNING = 0;
    else if (ev == JDH_EV_CLOSE) {
        LOCK();
        QUIT = 1;
        UNLOCK();
        return;
    } else if (ev != JDH_EV_OPEN && ev != JDH_EV_TAB && ev != JDH_EV_OPTION && ev != JDH_EV_SAVE) return;
    push();
}

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    H = h;
    if (!JDH_HAS_PORTABLE(h) || !h->uOn) return 0; /* OS 공통 칸이 있는 Dev. (0.10.1 이상) 만 */
    if (h->uOption) {
        h->uOption("discord.on", T("OPT_ON"), 1);
        h->uOption("discord.file", T("OPT_FILE"), 1);
        h->uOption("discord.project", T("OPT_PROJECT"), 1);
    }
    const char *p = h->uProject ? h->uProject() : "";
    if (p && *p) {
        snprintf(PROJ, sizeof PROJ, "%s", p);
        PROJ_T = (long long)time(NULL);
    }
#ifdef _WIN32
    InitializeCriticalSection(&LK);
#endif
    h->uOn(onEvent, NULL);
    push();
#ifdef _WIN32
    TH = CreateThread(NULL, 0, worker, NULL, 0, NULL);
#else
    THon = pthread_create(&TH, NULL, worker, NULL) == 0;
#endif
    return 1;
}

JDH_PLUGIN void jdh_plugin_stop(void) { /* 상태를 지우고 연결을 닫을 때까지 (최대 2 초) 기다림 */
    LOCK();
    QUIT = 1;
    UNLOCK();
#ifdef _WIN32
    if (TH) {
        WaitForSingleObject(TH, 2000);
        CloseHandle(TH);
        TH = NULL;
    }
#else
    if (THon) {
        for (int i = 0; i < 40; i++) {
            if (pthread_tryjoin_np(TH, NULL) == 0) {
                THon = 0;
                break;
            }
            sleepMs(50);
        }
        if (THon) {
            pthread_detach(TH);
            THon = 0;
        }
    }
#endif
}
