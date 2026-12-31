/* l1_link.c — 연결 · 방장 · 참가자 · 파일 주고받기
 * locmitt.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#ifdef _WIN32
#define _CRT_RAND_S
#endif
#include <ctype.h>
#include "../rt.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <pthread.h>
#include <time.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <unistd.h>
#ifndef JB_WASM
#include <ifaddrs.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#endif
#endif
int jdh_ws_open(const char *url);
int jdh_ws_state(int id);
int jdh_ws_send(int id, const void *data, int n, int text);
int jdh_ws_peek(int id);
int jdh_ws_recv(int id, void *buf, int n);
void jdh_ws_close(int id);
int jdh_srv_listen(int port, int flags);
int jdh_srv_ws(int sid);
int jdh_srv_next(int sid);
void jdh_srv_close(int sid);
int jdh_srv_limit(int sid, int max_bytes, int per_sec);
int jdh_req_info(int id, int what, char *out, int n);
int jdh_req_respond(int rid, int status, const char *headers, const void *body, int n);
char *peer_jfield(const char *s, const char *key);
char *peer_jstr(const char *s, const char *key);
int peer_jparse(const char *s, Value *v);
int peer_jok(const char *s);
void peer_lan_addr(char *out, int n);
long long peer_ms(void);
#ifdef JB_WASM
/* APK 의 실행기 (Java) 가 여는 방 — HTML (브라우저) 에서는 0 (wasm/jbw/) */
__attribute__((import_module("jbwl"), import_name("listen"))) int jbwl_listen(int port);
__attribute__((import_module("jbwl"), import_name("accept"))) int jbwl_accept(int sid);
__attribute__((import_module("jbwl"), import_name("close"))) void jbwl_close(int sid);
__attribute__((import_module("jbwl"), import_name("lan"))) int jbwl_lan(char *out, int n);
#endif

#define LM_PORT 7350
#define LM_MAXP 64

/* 방장 쪽 참가자 연결 · hello: 0 기다림 · 1 들어옴 · -1 거절 (곧 닫음) */
typedef struct {
    int id, link, hello;
    long long t0;
} LG;

typedef struct {
    char *kind;
    int from;
    char *json;
} LQ; /* 받은 것 (글자만 — 값은 receive 에서) */

static pthread_mutex_t LMU = PTHREAD_MUTEX_INITIALIZER;
static int ROLE; /* 0 없음 · 1 방장 · 2 참가자 */
static int SRV, PORT, MAXP, NEXTID, ME;
/* 참가자: 방장과의 연결 · 0 들어가는 중 · 1 들어옴 · 2 끝남 · 3 거절됨 · HELLO = 보냈음 */
static int LINK, GST, HELLO;
static unsigned PIN;
static char SERIAL[40], GAME[16], DENY[16];
static LG G[LM_MAXP + 8];
static int NG;
static int MEM[LM_MAXP + 1];
static int NMEM;
static LQ *Q;
static int NQ;
static long long QB; /* QB = 쌓인 글자 수 */
#define LM_QBYTES (64ll << 20)
static int THR;
/* 짧은 코드 (공개 MQTT 중계 · 아래 「짧은 코드」) */
static char CODE[16]; /* 방장: 방 코드 10자 ("" = 없음) */
#ifndef JB_WASM
static void *unmapThread(void *a);
#endif
static char NETSERIAL[40]; /* 방장: 인터넷용 일련번호 (UPnP 로 공유기에 포트를 열었을 때 · "" = 없음) */
static int UPNP_GEN; /* 방을 다시 열면 늘어남 (늦게 끝난 UPnP 를 버림) */
static void rlCloseAll(void);
static void hpPump(void);
static void gcPump(void);

/* ---- WebRTC DataChannel (코드 교환) — wasm = 브라우저 RTCPeerConnection (wasm/jbw/ 의 jbwr) · EXE = libdatachannel
 *   (rtc.c) ----
 *   new(먼저 = 1 · 답 = 0, STUN) → 번호 · remote(번호, SDP) · local(번호, 글자, n) = 내 SDP (후보를 다 모은 뒤 ·
 *     아직이면 -1 · 실패 -2)
 *   state = 0 이어지는 중 · 1 열림 · 2 닫힘 · send · peek · recv · close 는 WebSocket 과 같은 뜻 */
int lm_rtc_new(int offerer, const char *stun);
int lm_rtc_remote(int id, const char *sdp);
int lm_rtc_local(int id, char *out, int n);
int lm_rtc_state(int id);
int lm_rtc_send(int id, const char *s, int n);
int lm_rtc_peek(int id);
int lm_rtc_recv(int id, char *buf, int n);
void lm_rtc_close(int id);
#define LM_STUN \
    "stun:stun.l.google.com:19302,stun:stun.cloudflare.com:3478,stun:stun1.l.google.com:19302" /* 공개 STUN 여러 곳 (쉼표) — 바깥에서 보이는 내 주소만 알려 줌 (데이터는 지나가지 않음) · 한 곳이 막혀도 됨 */

/* ---- 연결: 양수 = WebSocket (일련번호) · 음수 = DataChannel (코드 교환) ---- */
static int lkSend(int l, const char *s) {
    return l > 0 ? jdh_ws_send(l, s, (int)strlen(s), 1) : l < 0 ? lm_rtc_send(-l, s, (int)strlen(s)) : 0;
}

static int lkState(int l) { return l > 0 ? jdh_ws_state(l) : l < 0 ? lm_rtc_state(-l) : 2; }

static char *lkRecv(int l) {
    if (!l) return NULL;
    int n = l > 0 ? jdh_ws_peek(l) : lm_rtc_peek(-l);
    if (n < 0) return NULL;
    char *b = malloc((size_t)n + 1);
    int got = l > 0 ? jdh_ws_recv(l, b, n) : lm_rtc_recv(-l, b, n);
    b[got > 0 ? got : 0] = 0;
    return b;
}

static void lkClose(int l) {
    if (l > 0) jdh_ws_close(l);
    else if (l < 0) lm_rtc_close(-l);
}

static int lmListen(int port) {
#ifdef JB_WASM
    return jbwl_listen(port);
#else
    int s = jdh_srv_listen(port, 0);
    if (s > 0) jdh_srv_limit(s, 0, 30); /* 한 곳에서 1 초에 30 번까지 접속 */
    return s; /* 모든 주소 (같은 네트워크의 휴대폰 등 · 처음이면 방화벽이 물을 수 있음) */
#endif
}

static int lmAccept(int s) {
#ifdef JB_WASM
    return jbwl_accept(s);
#else
    /* HTTP 는 받지 않음 */
    for (int r; (r = jdh_srv_next(s));) {
        const char *b = "Locmitt";
        jdh_req_respond(r, 426, "Content-Type: text/plain", b, (int)strlen(b));
    }
    return jdh_srv_ws(s);
#endif
}

static void lmUnlisten(int s) {
#ifdef JB_WASM
    jbwl_close(s);
#else
    jdh_srv_close(s);
#endif
}

/* ---- 받은 것 · 방의 사람 ---- */
static void qpush(const char *kind, int from, const char *json) {
    long long L = json ? (long long)strlen(json) : 1;
    int cut = 0;
    /* 아무도 꺼내지 않으면 오래된 것부터 버림 */
    while (cut < NQ && (NQ - cut >= 10000 || QB + L > LM_QBYTES)) {
        QB -= (long long)strlen(Q[cut].json);
        free(Q[cut].kind);
        free(Q[cut].json);
        cut++;
    }
    if (cut) {
        memmove(Q, Q + cut, sizeof(LQ) * (NQ - cut));
        NQ -= cut;
    }
    QB += L;
    Q = realloc(Q, sizeof(LQ) * (NQ + 1));
    Q[NQ].kind = strdup(kind);
    Q[NQ].from = from;
    Q[NQ].json = strdup(json ? json : "0");
    NQ++;
}

static void qclear(void) {
    for (int i = 0; i < NQ; i++) {
        free(Q[i].kind);
        free(Q[i].json);
    }
    NQ = 0;
    QB = 0;
}

static void memAdd(int id) {
    for (int i = 0; i < NMEM; i++)
        if (MEM[i] == id) return;
    if (NMEM < LM_MAXP) MEM[NMEM++] = id;
}

static void memDel(int id) {
    for (int i = 0; i < NMEM; i++)
        if (MEM[i] == id) {
            memmove(MEM + i, MEM + i + 1, sizeof(int) * (NMEM - i - 1));
            NMEM--;
            return;
        }
}

static char *fmtS(const char *f, ...) {
    va_list a;
    va_start(a, f);
    int n = vsnprintf(NULL, 0, f, a);
    va_end(a);
    char *o = malloc((size_t)n + 1);
    va_start(a, f);
    vsnprintf(o, (size_t)n + 1, f, a);
    va_end(a);
    return o;
}

/* ---- 방장 ---- */
static void hostBcast(const char *m, int except) {
    for (int k = 0; k < NG; k++)
        if (G[k].hello == 1 && G[k].id != except) lkSend(G[k].link, m);
}

/* 일련번호의 PIN 은 12 비트라 마구 넣어 보면 금방 맞음 → 보낸 곳 (IP) 마다 5 번까지 바로 · 그 뒤로는 틀릴 때마다
 * 기다림이 두 배 (1 초 ~ 60 초) · 10 분 조용하면 잊음 */
typedef struct {
    char ip[64];
    int bad;
    long long until, last;
} PTry;

static PTry PT[64];
static int NPT;

static void lkIp(int l, char *o, int n) { /* 보낸 곳 (포트 없이) · 모르면 "" (휴대폰 방장 · 짧은 코드) */
    o[0] = 0;
#ifndef JB_WASM
    if (l > 0) {
        char a[96] = "";
        jdh_req_info(l, 3, a, sizeof a);
        char *c = strrchr(a, ':');
        if (c) *c = 0;
        snprintf(o, (size_t)n, "%s", a);
    }
#else
    (void)l;
    (void)n;
#endif
}

static PTry *pinTry(int link) {
    char ip[64];
    lkIp(link, ip, sizeof ip);
    long long now = peer_ms();
    int old = 0;
    for (int i = 0; i < NPT; i++) {
        if (!strcmp(PT[i].ip, ip)) {
            if (now - PT[i].last > 600000) PT[i].bad = 0;
            return &PT[i];
        }
        if (PT[i].last < PT[old].last) old = i;
    }
    PTry *p = &PT[NPT < 64 ? NPT++ : old];
    memset(p, 0, sizeof *p);
    snprintf(p->ip, sizeof p->ip, "%s", ip);
    p->last = now;
    return p;
}

static void hostMsg(LG *g, const char *m) {
    char *t = peer_jstr(m, "t");
    if (!t) return;
    if (g->hello == 0 && !strcmp(t, "hello")) {
        char *pin = peer_jfield(m, "pin"), *game = peer_jstr(m, "game");
        /* 짧은 코드로 온 연결은 이미 50 비트 코드를 앎 */
        PTry *pt = g->link > 0 ? pinTry(g->link) : NULL;
        long long now = peer_ms();
        int badPin = !pin || (unsigned)strtoul(pin, NULL, 10) != PIN, wait = pt && now < pt->until;
        if (badPin && pt && !wait) {
            pt->last = now;
            if (++pt->bad >= 5) pt->until = now + (pt->bad >= 11 ? 60000 : 1000ll << (pt->bad - 5));
        }
        const char *why = wait                          ? "slow"
                          : badPin                      ? "pin"
                          : !game || strcmp(game, GAME) ? "game"
                          : NMEM >= MAXP                ? "full"
                                                        : NULL;
        if (why) {
            char *d = fmtS("{\"t\":\"deny\",\"why\":\"%s\"}", why);
            lkSend(g->link, d);
            free(d);
            g->hello = -1;
            g->t0 = peer_ms();
        } else {
            g->hello = 1;
            g->id = ++NEXTID;
            memAdd(g->id);
            size_t cap = 64 + NMEM * 12;
            char *pl = malloc(cap);
            pl[0] = 0;
            for (int i = 0; i < NMEM; i++) {
                char b[16];
                snprintf(b, sizeof b, "%s%d", i ? "," : "", MEM[i]);
                strcat(pl, b);
            }
            char *w = fmtS("{\"t\":\"welcome\",\"me\":%d,\"max\":%d,\"peers\":[%s]}", g->id, MAXP, pl);
            lkSend(g->link, w);
            free(w);
            free(pl);
            char *j = fmtS("{\"t\":\"join\",\"p\":%d}", g->id);
            hostBcast(j, g->id);
            free(j);
            qpush("join", g->id, "0");
        }
        free(pin);
        free(game);
    } else if (g->hello == 1 && !strcmp(t, "msg")) {
        char *to = peer_jfield(m, "to"), *v = peer_jfield(m, "v"), *sk = peer_jfield(m, "skip");
        int tn = to ? atoi(to) : 0;
        int skip[LM_MAXP], ns = 0; /* 보낸 사람이 바로 (참가자끼리) 보낸 번호 — 방장은 그들에게 다시 전하지 않음 */
        if (sk)
            for (char *p = sk; *p && ns < LM_MAXP;) {
                if (*p >= '0' && *p <= '9') skip[ns++] = (int)strtol(p, &p, 10);
                else p++;
            }
        if (peer_jok(v)) { /* 온전한 값만 받고 전함 */
            if (tn == 0 || tn == ME) qpush("msg", g->id, v);
            if (tn != ME) {
                char *o = fmtS("{\"t\":\"msg\",\"from\":%d,\"v\":%s}", g->id, v);
                for (int k = 0; k < NG; k++) {
                    if (G[k].hello != 1 || G[k].id == g->id || (tn && G[k].id != tn)) continue;
                    int sk2 = 0;
                    for (int q = 0; q < ns; q++)
                        if (skip[q] == G[k].id) sk2 = 1;
                    if (!sk2) lkSend(G[k].link, o);
                }
                free(o);
            }
        }
        free(to);
        free(v);
        free(sk);
    } else if (g->hello == 1 && !strcmp(t, "sig")) { /* 참가자끼리 바로 이을 때의 코드 — 받을 사람에게 그대로 전함 */
        char *to = peer_jfield(m, "to"), *k = peer_jfield(m, "k"), *cd = peer_jfield(m, "c");
        int tn = to ? atoi(to) : 0;
        if (k && cd && k[0] == '"' && cd[0] == '"' && peer_jok(k) && peer_jok(cd)) {
            char *o = fmtS("{\"t\":\"sig\",\"from\":%d,\"k\":%s,\"c\":%s}", g->id, k, cd);
            for (int q = 0; q < NG; q++)
                if (G[q].hello == 1 && G[q].id == tn) lkSend(G[q].link, o);
            free(o);
        }
        free(to);
        free(k);
        free(cd);
    } else if (!strcmp(t, "ping")) {
        char *v = peer_jfield(m, "v");
        char *o = fmtS("{\"t\":\"pong\",\"v\":%s}", peer_jok(v) ? v : "0");
        lkSend(g->link, o);
        free(o);
        free(v);
    }
    free(t);
}

static void hostPump(void) {
    long long now = peer_ms();
    hpPump(); /* 짧은 코드: 중계로 온 참가자 */
    for (int w; SRV > 0 && (w = lmAccept(SRV));) {
        /* 인사 없이 자리만 잡는 접속: 한 곳에서 8 개까지 · 넘치거나 자리가 없으면 가장 오래된 것부터 끊음 */
        char ip[64], b[64];
        lkIp(w, ip, sizeof ip);
        int same = 0, old = -1;
        for (int i = 0; i < NG; i++)
            if (G[i].hello != 1) {
                lkIp(G[i].link, b, sizeof b);
                int s = !strcmp(ip, b);
                same += s;
                if ((s || NG >= LM_MAXP + 8) && (old < 0 || G[i].t0 < G[old].t0)) old = i;
            }
        if (old >= 0 && (same >= 8 || NG >= LM_MAXP + 8)) {
            lkClose(G[old].link);
            memmove(G + old, G + old + 1, sizeof(LG) * (NG - old - 1));
            NG--;
        }
        if (NG >= LM_MAXP + 8) {
            lkClose(w);
            continue;
        }
        G[NG].id = 0;
        G[NG].link = w;
        G[NG].hello = 0;
        G[NG].t0 = now;
        NG++;
    }
    for (int i = 0; i < NG; i++) {
        LG *g = &G[i];
        for (char *m; g->hello >= 0 && (m = lkRecv(g->link)); free(m)) hostMsg(g, m);
        int s = lkState(g->link);
        int dead = s >= 2 || s < 0 || (g->hello == 0 && now - g->t0 > 10000) || (g->hello < 0 && now - g->t0 > 1000);
        if (!dead) continue;
        lkClose(g->link);
        if (g->hello == 1) {
            memDel(g->id);
            char *j = fmtS("{\"t\":\"left\",\"p\":%d}", g->id);
            int id = g->id;
            G[i] = G[--NG];
            hostBcast(j, 0);
            free(j);
            qpush("leave", id, "0");
            i--;
            continue;
        }
        G[i--] = G[--NG];
    }
}

/* ---- 참가자끼리 바로 (방장이 다리를 놓음 · WebRTC) — 안 되면 (중계 서버 없음 · 15초) 계속 방장을 거침
 *   번호가 작은 쪽이 먼저 (새로 들어온 사람의 "join" 을 받은 참가자들) · 코드는 방장을 거쳐
 *     {"t":"sig","to":n,"k":"offer|answer","c":"LM…"}
 *   열린 뒤: 그 사람에게 가는 것은 바로 · 모두에게 보낼 때는 바로 보낸 번호를 방장에게 "skip" 으로 알림 (두 번 받지
 *     않게) · 차례는 바뀔 수 있음 */
static char *sdpPack(const char *sdp, int kind, int slot);
static char *sdpUnpack(const char *code, int *kind, int *slot, uint32_t *game, unsigned *pin);

/* st: 1 먼저 (내 코드를 모으는 중) · 2 답 (모으는 중) · 3 열리기를 기다림 · 4 열림 */
typedef struct {
    int id, rtc, st;
    long long t0;
} DL;

static DL D[LM_MAXP];
static int ND;

static int dlFind(int id) {
    for (int i = 0; i < ND; i++)
        if (D[i].id == id) return i;
    return -1;
}

static void dlDrop(int i) {
    lm_rtc_close(D[i].rtc);
    D[i] = D[--ND];
}

static void dlClear(void) {
    while (ND) dlDrop(0);
}

static int dlOff(void) {
    const char *e = getenv("JDH_LOCMITT_NODIRECT");
    return e && *e == '1';
} /* 시험: 늘 방장을 거침 */

static void dlStart(int id) {
    if (dlOff() || id <= ME || id == 1 || dlFind(id) >= 0 || ND >= LM_MAXP) return;
    int r = lm_rtc_new(1, LM_STUN);
    if (r <= 0) return; /* WebRTC 가 없는 판 (EXE 에 라이브러리 없음) 이면 방장을 거침 */
    D[ND].id = id;
    D[ND].rtc = r;
    D[ND].st = 1;
    D[ND].t0 = peer_ms();
    ND++;
}

static void dlSig(int from, const char *k, const char *code) {
    int kind, slot;
    uint32_t g;
    unsigned pin;
    char *sdp = sdpUnpack(code, &kind, &slot, &g, &pin);
    if (!sdp) return;
    int i = dlFind(from);
    if (!strcmp(k, "offer") && !dlOff()) {
        if (i >= 0) dlDrop(i);
        int r = lm_rtc_new(0, LM_STUN);
        if (r > 0 && lm_rtc_remote(r, sdp) && ND < LM_MAXP) {
            D[ND].id = from;
            D[ND].rtc = r;
            D[ND].st = 2;
            D[ND].t0 = peer_ms();
            ND++;
        } else if (r > 0) lm_rtc_close(r);
    } else if (!strcmp(k, "answer") && i >= 0 && D[i].st == 3) lm_rtc_remote(D[i].rtc, sdp);
    free(sdp);
}

static void dlPump(void) {
    long long now = peer_ms();
    for (int i = 0; i < ND; i++) {
        DL *d = &D[i];
        if (d->st == 1 || d->st == 2) {
            char buf[8192];
            int r = lm_rtc_local(d->rtc, buf, sizeof buf);
            if (r > 0) {
                buf[r < (int)sizeof buf ? r : (int)sizeof buf - 1] = 0;
                char *code = sdpPack(buf, d->st == 1 ? 1 : 2, 0);
                if (code) {
                    char *o = fmtS("{\"t\":\"sig\",\"to\":%d,\"k\":\"%s\",\"c\":\"%s\"}", d->id,
                                   d->st == 1 ? "offer" : "answer", code);
                    lkSend(LINK, o);
                    free(o);
                    free(code);
                    d->st = 3;
                } else {
                    dlDrop(i--);
                    continue;
                }
            } else if (r == -2) {
                dlDrop(i--);
                continue;
            }
        }
        int s = lm_rtc_state(d->rtc);
        if (d->st == 3 && s == 1) d->st = 4;
        if (d->st == 4)
            for (char *m; (m = lkRecv(-d->rtc)); free(m)) { /* 바로 온 것 — 보낸 번호는 이 연결의 번호 */
                char *t = peer_jstr(m, "t"), *v = peer_jfield(m, "v");
                if (t && !strcmp(t, "msg") && peer_jok(v)) qpush("msg", d->id, v);
                free(t);
                free(v);
            }
        if (s >= 2 || s < 0 || (d->st < 4 && now - d->t0 > 15000)) dlDrop(i--);
    }
}

static int dlOpen(int id) {
    int i = dlFind(id);
    return i >= 0 && D[i].st == 4 && lm_rtc_state(D[i].rtc) == 1;
}

/* ---- 참가자 ---- */
static void guestMsg(const char *m) {
    char *t = peer_jstr(m, "t");
    if (!t) return;
    if (!strcmp(t, "welcome")) {
        char *me = peer_jfield(m, "me"), *mx = peer_jfield(m, "max"), *pl = peer_jfield(m, "peers");
        ME = me ? atoi(me) : 0;
        MAXP = mx ? atoi(mx) : 0;
        NMEM = 0;
        if (pl)
            for (char *p = pl; *p;) {
                if (*p >= '0' && *p <= '9') {
                    memAdd((int)strtol(p, &p, 10));
                } else p++;
            }
        GST = 1;
        free(me);
        free(mx);
        free(pl);
    } else if (!strcmp(t, "deny")) {
        char *w = peer_jstr(m, "why");
        snprintf(DENY, sizeof DENY, "%s", w ? w : "?");
        free(w);
        GST = 3;
    } else if (!strcmp(t, "join") || !strcmp(t, "left")) {
        char *p = peer_jfield(m, "p");
        int id = p ? atoi(p) : 0;
        free(p);
        if (t[0] == 'j') {
            memAdd(id);
            qpush("join", id, "0");
            dlStart(id);
        } else {
            memDel(id);
            int i = dlFind(id);
            if (i >= 0) dlDrop(i);
            qpush("leave", id, "0");
        }
    } else if (!strcmp(t, "sig")) {
        char *f = peer_jfield(m, "from"), *k = peer_jstr(m, "k"), *cd = peer_jstr(m, "c");
        if (f && k && cd) dlSig(atoi(f), k, cd);
        free(f);
        free(k);
        free(cd);
    } else if (!strcmp(t, "msg")) {
        char *f = peer_jfield(m, "from"), *v = peer_jfield(m, "v");
        if (peer_jok(v)) qpush("msg", f ? atoi(f) : 0, v);
        free(f);
        free(v);
    }
    free(t);
}

static void guestPump(void) {
    gcPump(); /* 짧은 코드: 중계로 방장과 연결 정보를 주고받음 */
    if (GST >= 2) return;
    int s = lkState(LINK);
    if (s == 1 && !HELLO) {
        char *h = fmtS("{\"t\":\"hello\",\"v\":1,\"pin\":%u,\"game\":\"%s\"}", PIN, GAME);
        lkSend(LINK, h);
        free(h);
        HELLO = 1;
    }
    for (char *m; GST < 2 && (m = lkRecv(LINK)); free(m)) guestMsg(m);
    if (GST == 1) dlPump();
    if (GST < 2 && (s >= 2 || s < 0)) {
        if (GST == 1) qpush("end", 0, "0");
        GST = 2;
        NMEM = 0;
    }
    if (GST >= 2) {
        lkClose(LINK);
        LINK = 0;
        dlClear();
    }
}

static void pumpL(void) {
    if (ROLE == 1) hostPump();
    else if (ROLE == 2) guestPump();
}

/* wasm: 차례마다 (wasm.c 의 jbw_next) */
void lm_tick(void) {
    if (!ROLE) return;
    pthread_mutex_lock(&LMU);
    pumpL();
    pthread_mutex_unlock(&LMU);
}
#ifndef JB_WASM
static void *pumpThread(void *a) {
    (void)a;
    for (;;) {
        pthread_mutex_lock(&LMU);
        pumpL();
        pthread_mutex_unlock(&LMU);
#ifdef _WIN32
        Sleep(4);
#else
        usleep(4000);
#endif
    }
    return NULL;
}
#endif
static void startPump(void) {
#ifndef JB_WASM
    if (THR) return;
    THR = 1;
    pthread_t th;
    pthread_create(&th, NULL, pumpThread, NULL);
    pthread_detach(th);
#endif
}

static int WASIN; /* 방에 있다가 나왔음 */

static void closeAll(void) {
    rlCloseAll();
    UPNP_GEN++;
#ifndef JB_WASM
    /* 공유기의 포트를 닫음 (기다리지 않음) */
    if (NETSERIAL[0]) {
        pthread_t th;
        if (pthread_create(&th, NULL, unmapThread, NULL) == 0) pthread_detach(th);
    }
#endif
    NETSERIAL[0] = 0;
    if (ROLE == 1) {
        for (int k = 0; k < NG; k++) lkClose(G[k].link);
        NG = 0;
        if (SRV > 0) lmUnlisten(SRV);
        SRV = 0;
    }
    if (ROLE == 2) {
        lkClose(LINK);
        LINK = 0;
        dlClear();
    }
    if (ROLE) WASIN = 1;
    ROLE = 0;
    ME = 0;
    NMEM = 0;
    SERIAL[0] = 0;
    GST = 0;
    HELLO = 0;
    DENY[0] = 0;
    qclear();
}

void lm_close_all(void) {
    pthread_mutex_lock(&LMU);
    closeAll();
    pthread_mutex_unlock(&LMU);
}

/* ---- UPnP (EXE 만 · upnp.c): 공유기에 방의 포트를 열어 인터넷에서도 일련번호로 (lm.netSerial) — 뒤에서 (방 열기는
 * 기다리지 않음) ---- */
#ifndef JB_WASM
unsigned upnp_map(int port, const char *lan, char *why, int wn);
void upnp_unmap(void);
static int serialMake(unsigned ip, int port, unsigned pin, char *out, int n);

typedef struct {
    int port, gen;
    char lan[64];
} UpArg;

static void *upnpThread(void *a) {
    UpArg *u = a;
    char why[160];
    unsigned pub = upnp_map(u->port, u->lan, why, sizeof why);
    pthread_mutex_lock(&LMU);
    if (u->gen == UPNP_GEN && ROLE == 1 && SRV > 0) {
        if (pub && serialMake(pub, u->port, PIN, NETSERIAL, sizeof NETSERIAL))
            rt_sys("⇄ Locmitt 공유기에 포트 %d 을(를) 열었습니다 — 인터넷용 일련번호 %s (%u.%u.%u.%u)", u->port,
                   NETSERIAL, pub >> 24, (pub >> 16) & 255, (pub >> 8) & 255, pub & 255);
        else
            rt_sys("⇄ Locmitt 인터넷용 일련번호를 만들지 못했습니다 — %s (같은 네트워크 일련번호 · 짧은 코드는 그대로)",
                   why);
    } else if (pub) upnp_unmap();
    pthread_mutex_unlock(&LMU);
    free(u);
    return NULL;
}

static void *unmapThread(void *a) {
    (void)a;
    upnp_unmap();
    return NULL;
}
#endif
/* ---- 일련번호: 방장의 같은 네트워크 주소 (사설 IPv4) · 포트 · 방 PIN 을 수 하나로 ----
 *   끝 2비트 = 주소 종류 (0 = 192.168.c.d · 1 = 172.16~31.x.y · 2 = 10.x.y.z · 3 = 공인 주소 32비트 (UPnP ·
 *     lm.netSerial) · 0 이면 127.0.0.1 (이 PC · 시험)) · 다음 12비트 = PIN
 *   다음 1비트 = 기본 포트 (7350) 가 아님 → 4비트 (7350 + 0 ~ 15) · 나머지 = 주소 (16 · 20 · 24비트) → 192.168 =
 *     10자리 이하 · 172.16 = 11 · 10.x = 12 */
static int serialMake(unsigned ip, int port, unsigned pin, char *out, int n) {
    unsigned a = ip >> 24, b = (ip >> 16) & 255, c = (ip >> 8) & 255, d = ip & 255;
    uint64_t N;
    int type;
    if (ip == 0x7f000001u) {
        type = 3;
        N = 0;
    } /* 이 PC (시험) */
    else if (a == 192 && b == 168) {
        type = 0;
        N = (c << 8) | d;
    } else if (a == 172 && (b & 0xf0) == 16) {
        type = 1;
        N = ((uint64_t)(b & 15) << 16) | (c << 8) | d;
    } else if (a == 10) {
        type = 2;
        N = ((uint64_t)b << 16) | (c << 8) | d;
    }
    /* 공인 주소 (UPnP 로 공유기에 포트를 연 방장 · lm.netSerial · 16자리 이하) */
    else if (a && a < 224) {
        type = 3;
        N = ip;
    } else return 0;
    if (port < LM_PORT || port > LM_PORT + 15) return 0;
    if (port != LM_PORT) N = (((N << 4) | (unsigned)(port - LM_PORT)) << 1) | 1;
    else N <<= 1;
    N = (((N << 12) | (pin & 4095)) << 2) | (unsigned)type;
    char dg[24];
    snprintf(dg, sizeof dg, "%llu", (unsigned long long)N);
    int L = (int)strlen(dg), w = 0; /* 뒤에서부터 4자리씩 - 로 나눔 (예: 12-3456-7890) */
    for (int i = 0; i < L && w < n - 2; i++) {
        if (i && (L - i) % 4 == 0) out[w++] = '-';
        out[w++] = dg[i];
    }
    out[w] = 0;
    return 1;
}

static int serialRead(const char *s, unsigned *ip, int *port, unsigned *pin) {
    uint64_t N = 0;
    int nd = 0;
    for (const char *p = s; *p; p++) {
        if (*p >= '0' && *p <= '9') {
            if (++nd > 19) return 0;
            N = N * 10 + (uint64_t)(*p - '0');
        } else if (*p != '-' && *p != ' ') return 0;
    }
    if (nd < 1) return 0;
    int type = (int)(N & 3);
    N >>= 2;
    *pin = (unsigned)(N & 4095);
    N >>= 12;
    int pf = (int)(N & 1);
    N >>= 1;
    *port = LM_PORT;
    if (pf) {
        *port = LM_PORT + (int)(N & 15);
        N >>= 4;
    }
    if (type == 3) {
        if (N >> 32) return 0;
        *ip = N ? (unsigned)N : 0x7f000001u;
    } else if (type == 0) {
        if (N >> 16) return 0;
        *ip = (192u << 24) | (168u << 16) | (unsigned)N;
    } else if (type == 1) {
        if (N >> 20) return 0;
        *ip = (172u << 24) | ((16u | (unsigned)(N >> 16)) << 16) | (unsigned)(N & 0xffff);
    } else {
        if (N >> 24) return 0;
        *ip = (10u << 24) | (unsigned)N;
    }
    return 1;
}
