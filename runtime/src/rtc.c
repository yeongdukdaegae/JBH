/* Locmitt 의 코드 교환 (WebRTC DataChannel) — EXE 판
 *   JB_RTC 를 정하고 libdatachannel (C API · rtc/rtc.h) 과 같이 빌드하면 진짜 연결 · 아니면 「이 판에서는 쓸 수
 *     없음」 (lm_rtc_new = 0)
 *   jdh build exe 는 프로젝트가 Use Locmitt 을 쓸 때만 JB_RTC + libdatachannel 을 붙임 (SDK 의 runtime/rtc)
 *   wasm 판 (HTML · APK) 은 이 파일 대신 브라우저의 RTCPeerConnection (wasm/jbw/ 의 jbwr · locmitt.c 아래쪽)
 *   뜻은 jbwr 와 같음: new(먼저, STUN) · remote(SDP) · local = 후보를 다 모은 내 SDP (아직 -1 · 실패 -2) · state 0 /
 *     1 / 2 · send · peek · recv · close */
#ifndef JB_WASM
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#ifndef JB_RTC
int lm_rtc_new(int offerer, const char *stun) {
    (void)offerer;
    (void)stun;
    return 0;
}

int lm_rtc_remote(int id, const char *sdp) {
    (void)id;
    (void)sdp;
    return 0;
}

int lm_rtc_local(int id, char *out, int n) {
    (void)id;
    (void)out;
    (void)n;
    return -2;
}

int lm_rtc_state(int id) {
    (void)id;
    return 2;
}

int lm_rtc_send(int id, const char *s, int n) {
    (void)id;
    (void)s;
    (void)n;
    return 0;
}

int lm_rtc_peek(int id) {
    (void)id;
    return -1;
}

int lm_rtc_recv(int id, char *buf, int n) {
    (void)id;
    (void)buf;
    (void)n;
    return -1;
}

void lm_rtc_close(int id) { (void)id; }
#else
#include <pthread.h>
#ifndef RTC_STATIC
#define RTC_STATIC /* 정적 라이브러리로 붙임 (Windows 의 dllimport 를 쓰지 않음) */
#endif
#include <rtc/rtc.h>

typedef struct Msg {
    struct Msg *next;
    int n;
    char b[];
} Msg;

typedef struct {
    int used, pc, dc, st, gathered, failed;
    size_t qbytes;
    Msg *qh, *qt;
} R;

#define NR 64
static R RS[NR + 1];
static pthread_mutex_t MU = PTHREAD_MUTEX_INITIALIZER;
static int inited;

static R *rOfPc(int pc) {
    for (int i = 1; i <= NR; i++)
        if (RS[i].used && RS[i].pc == pc) return &RS[i];
    return NULL;
}

static R *rOfDc(int dc) {
    for (int i = 1; i <= NR; i++)
        if (RS[i].used && RS[i].dc == dc) return &RS[i];
    return NULL;
}

static void RTC_API onGather(int pc, rtcGatheringState s, void *u) {
    (void)u;
    pthread_mutex_lock(&MU);
    R *r = rOfPc(pc);
    if (r && s == RTC_GATHERING_COMPLETE) r->gathered = 1;
    pthread_mutex_unlock(&MU);
}

static void RTC_API onState(int pc, rtcState s, void *u) {
    (void)u;
    pthread_mutex_lock(&MU);
    R *r = rOfPc(pc);
    if (r && (s == RTC_FAILED || s == RTC_CLOSED || s == RTC_DISCONNECTED)) r->st = 2;
    pthread_mutex_unlock(&MU);
}

static void RTC_API onOpen(int dc, void *u) {
    (void)u;
    pthread_mutex_lock(&MU);
    R *r = rOfDc(dc);
    if (r && r->st == 0) r->st = 1;
    pthread_mutex_unlock(&MU);
}

static void RTC_API onClosed(int dc, void *u) {
    (void)u;
    pthread_mutex_lock(&MU);
    R *r = rOfDc(dc);
    if (r) r->st = 2;
    pthread_mutex_unlock(&MU);
}

static void RTC_API onMsg(int dc, const char *m, int size, void *u) {
    (void)u;
    int n = size < 0 ? (int)strlen(m) : size; /* size < 0 = 글자 메시지 */
    pthread_mutex_lock(&MU);
    R *r = rOfDc(dc);
    if (r && r->qbytes + (size_t)n <= 16u * 1024 * 1024) { /* 쌓인 메시지 16MB 까지 (WebSocket 과 같음) */
        Msg *x = malloc(sizeof(Msg) + (size_t)n + 1);
        x->next = NULL;
        x->n = n;
        memcpy(x->b, m, (size_t)n);
        x->b[n] = 0;
        if (r->qt) r->qt->next = x;
        else r->qh = x;
        r->qt = x;
        r->qbytes += (size_t)n;
    }
    pthread_mutex_unlock(&MU);
}

static void hookDc(R *r, int dc) {
    r->dc = dc;
    rtcSetOpenCallback(dc, onOpen);
    rtcSetClosedCallback(dc, onClosed);
    rtcSetMessageCallback(dc, onMsg);
    if (rtcIsOpen(dc) && r->st == 0) r->st = 1;
}

static void RTC_API onDc(int pc, int dc, void *u) {
    (void)u;
    pthread_mutex_lock(&MU);
    R *r = rOfPc(pc);
    if (r && r->dc <= 0) hookDc(r, dc);
    pthread_mutex_unlock(&MU);
}

int lm_rtc_new(int offerer, const char *stun) {
    if (!inited) {
        inited = 1;
        rtcInitLogger(RTC_LOG_NONE, NULL);
    }
    pthread_mutex_lock(&MU);
    int id = 0;
    for (int i = 1; i <= NR && !id; i++)
        if (!RS[i].used) id = i;
    if (!id) {
        pthread_mutex_unlock(&MU);
        return 0;
    }
    R *r = &RS[id];
    memset(r, 0, sizeof *r);
    r->used = 1;
    r->pc = -1;
    r->dc = -1;
    pthread_mutex_unlock(&MU);
    rtcConfiguration cfg;
    memset(&cfg, 0, sizeof cfg);
    char sl[512];
    snprintf(sl, sizeof sl, "%s", stun ? stun : "");
    const char *servers[8];
    int ns = 0; /* 쉼표로 여럿 */
    for (char *q = sl, *e; *q && ns < 8; q = e) {
        e = strchr(q, ',');
        if (e) *e++ = 0;
        else e = q + strlen(q);
        if (*q) servers[ns++] = q;
    }
    cfg.iceServers = servers;
    cfg.iceServersCount = ns;
    int pc = rtcCreatePeerConnection(&cfg);
    if (pc < 0) {
        r->used = 0;
        return 0;
    }
    pthread_mutex_lock(&MU);
    r->pc = pc;
    pthread_mutex_unlock(&MU);
    rtcSetGatheringStateChangeCallback(pc, onGather);
    rtcSetStateChangeCallback(pc, onState);
    rtcSetDataChannelCallback(pc, onDc);
    if (offerer) { /* 먼저 하는 쪽: DataChannel 을 만들면 내 SDP (offer) 를 만들고 후보를 모으기 시작 */
        int dc = rtcCreateDataChannel(pc, "lm");
        if (dc < 0) {
            rtcDeletePeerConnection(pc);
            r->used = 0;
            return 0;
        }
        pthread_mutex_lock(&MU);
        hookDc(r, dc);
        pthread_mutex_unlock(&MU);
    }
    return id;
}

static R *rOf(int id) { return id >= 1 && id <= NR && RS[id].used ? &RS[id] : NULL; }

int lm_rtc_remote(int id, const char *sdp) {
    R *r = rOf(id);
    if (!r) return 0;
    char ty[16] = "offer";
    if (rtcGetLocalDescriptionType(r->pc, ty, sizeof ty) > 0 && !strcmp(ty, "offer")) strcpy(ty, "answer");
    else strcpy(ty, "offer");
    if (rtcSetRemoteDescription(r->pc, sdp, ty) < 0) return 0;
    return 1;
}

int lm_rtc_local(int id, char *out, int n) {
    R *r = rOf(id);
    if (!r) return -2;
    pthread_mutex_lock(&MU);
    int g = r->gathered, f = r->failed;
    pthread_mutex_unlock(&MU);
    if (f) return -2;
    if (!g) return -1;
    int k = rtcGetLocalDescription(r->pc, out, n);
    return k > 0 ? (int)strlen(out) : -2;
}

int lm_rtc_state(int id) {
    R *r = rOf(id);
    if (!r) return 2;
    pthread_mutex_lock(&MU);
    int s = r->st;
    pthread_mutex_unlock(&MU);
    return s;
}

int lm_rtc_send(int id, const char *s, int n) {
    R *r = rOf(id);
    if (!r || lm_rtc_state(id) != 1) return 0;
    char *t = malloc((size_t)n + 1);
    memcpy(t, s, (size_t)n);
    t[n] = 0;
    int k = rtcSendMessage(r->dc, t, -1);
    free(t);
    return k >= 0;
}

int lm_rtc_peek(int id) {
    R *r = rOf(id);
    if (!r) return -1;
    pthread_mutex_lock(&MU);
    int k = r->qh ? r->qh->n : -1;
    pthread_mutex_unlock(&MU);
    return k;
}

int lm_rtc_recv(int id, char *buf, int n) {
    R *r = rOf(id);
    if (!r) return -1;
    pthread_mutex_lock(&MU);
    Msg *x = r->qh;
    if (!x) {
        pthread_mutex_unlock(&MU);
        return -1;
    }
    r->qh = x->next;
    if (!r->qh) r->qt = NULL;
    r->qbytes -= (size_t)x->n;
    pthread_mutex_unlock(&MU);
    int k = x->n < n ? x->n : n;
    memcpy(buf, x->b, (size_t)k);
    free(x);
    return k;
}

void lm_rtc_close(int id) {
    R *r = rOf(id);
    if (!r) return;
    int pc = r->pc, dc = r->dc;
    pthread_mutex_lock(&MU);
    r->used = 0;
    for (Msg *x = r->qh, *nx; x; x = nx) {
        nx = x->next;
        free(x);
    }
    r->qh = r->qt = NULL;
    pthread_mutex_unlock(&MU);
    if (dc >= 0) rtcDeleteDataChannel(dc);
    if (pc >= 0) {
        rtcClosePeerConnection(pc);
        rtcDeletePeerConnection(pc);
    }
}
#endif
#endif
