/* Locmitt — 같은 게임을 가진 사람끼리 주고받기 (EXE · HTML · APK · 서버 없음 · Use Locmitt call lm;)
 *   ① 일련번호 (같은 네트워크): 방장 lm.host(최대 인원);  (EXE · APK — 브라우저 (HTML) 는 포트를 열 수 없음) → 식 lm.serial
 *      참가자 lm.join("일련번호");  (모두) — 일련번호 = 방장의 같은 네트워크 주소 · 포트 · 방 PIN (네트워크에 알리는 방송 없이 HTML 도 참가)
 *   ③ 짧은 코드 (인터넷 · 셋 다 방장 · 참가): 방장 lm.offer() as ("코드") (10자) → 참가자 lm.answer("코드") as ("답신") (6자) → 방장 lm.accept("답신");
 *      공개 중계로 연결 정보만 · 이어진 뒤는 WebRTC (P2P) · 방장에게는 receive 에 ["knock", 0, "답신"] (누가 들어오려 함)
 *   주고받기: lm.send(값); (모두에게) · lm.sendTo(번호, 값); · lm.receive() as ("m"); → m = [종류, 보낸 번호, 값] — "join" · "leave" · "msg" · "end" (방이 닫힘)
 *      lm.leave(); (나감 · 방장이면 방을 닫음) · lm.kick(번호); (방장)
 *   식: lm.on (방에 있음) · lm.isHost · lm.me (내 번호 · 방장 = 1) · lm.count (방의 사람 수) · lm.msgs (쌓인 것) · lm.serial · lm.code (방장의 짧은 코드) · lm.peers ([번호, …]) · lm.direct (참가자끼리 바로 이어진 수)
 *   규약 (WebSocket · DataChannel 의 글자 메시지 하나 = JSON 하나):
 *      참가자 → 방장 {"t":"hello","v":1,"pin":N,"game":"…"} → {"t":"welcome","me":n,"max":m,"peers":[…]} 또는 {"t":"deny","why":"pin|game|full"}
 *      {"t":"join","p":n} · {"t":"left","p":n} (방장 → 모두) · 참가자 → 방장 {"t":"msg","to":0|n,"v":값} → 방장이 {"t":"msg","from":n,"v":값} 로 전함
 *   방장이 모두 이어 줌 (별 모양) · 참가자끼리는 방장이 다리를 놓아 WebRTC 로 바로 이음 (아래 「참가자끼리 바로」 · 안 되면 방장을 거침)
 *   EXE: 받기 · 전하기는 따로 도는 스레드가 함 (JB 코드가 lm 을 부르지 않아도 방장이 계속 전함) · 그 스레드는 글자만 다룸 (값은 receive 에서 만듦)
 *   wasm (HTML · APK): 스레드가 없어 lm 명령 · 식과 차례 넘김 (jbw_next → lm_tick) 마다 */
#ifdef _WIN32
#define _CRT_RAND_S
#endif
#include <ctype.h>
#include "rt.h"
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
int jdh_ws_open(const char *url); int jdh_ws_state(int id); int jdh_ws_send(int id, const void *data, int n, int text);
int jdh_ws_peek(int id); int jdh_ws_recv(int id, void *buf, int n); void jdh_ws_close(int id);
int jdh_srv_listen(int port, int flags); int jdh_srv_ws(int sid); int jdh_srv_next(int sid); void jdh_srv_close(int sid); int jdh_srv_limit(int sid, int max_bytes, int per_sec); int jdh_req_info(int id, int what, char *out, int n);
int jdh_req_respond(int rid, int status, const char *headers, const void *body, int n);
char *peer_jfield(const char *s, const char *key); char *peer_jstr(const char *s, const char *key); int peer_jparse(const char *s, Value *v); int peer_jok(const char *s);
void peer_lan_addr(char *out, int n); long long peer_ms(void);
#ifdef JB_WASM
/* APK 의 실행기 (Java) 가 여는 방 — HTML (브라우저) 에서는 0 (jbw.mjs) */
__attribute__((import_module("jbwl"), import_name("listen"))) int jbwl_listen(int port);
__attribute__((import_module("jbwl"), import_name("accept"))) int jbwl_accept(int sid);
__attribute__((import_module("jbwl"), import_name("close"))) void jbwl_close(int sid);
__attribute__((import_module("jbwl"), import_name("lan"))) int jbwl_lan(char *out, int n);
#endif

#define LM_PORT 7350
#define LM_MAXP 64
typedef struct { int id, link, hello; long long t0; } LG;   /* 방장 쪽 참가자 연결 · hello: 0 기다림 · 1 들어옴 · -1 거절 (곧 닫음) */
typedef struct { char *kind; int from; char *json; } LQ;     /* 받은 것 (글자만 — 값은 receive 에서) */
static pthread_mutex_t LMU = PTHREAD_MUTEX_INITIALIZER;
static int ROLE;                       /* 0 없음 · 1 방장 · 2 참가자 */
static int SRV, PORT, MAXP, NEXTID, ME;
static int LINK, GST, HELLO;           /* 참가자: 방장과의 연결 · 0 들어가는 중 · 1 들어옴 · 2 끝남 · 3 거절됨 · HELLO = 보냈음 */
static unsigned PIN; static char SERIAL[40], GAME[16], DENY[16];
static LG G[LM_MAXP + 8]; static int NG;
static int MEM[LM_MAXP + 1]; static int NMEM;
static LQ *Q; static int NQ; static long long QB;   /* QB = 쌓인 글자 수 */
#define LM_QBYTES (64ll << 20)
static int THR;
/* 짧은 코드 (공개 MQTT 중계 · 아래 「짧은 코드」) */
static char CODE[16];                  /* 방장: 방 코드 10자 ("" = 없음) */
#ifndef JB_WASM
static void *unmapThread(void *a);
#endif
static char NETSERIAL[40];             /* 방장: 인터넷용 일련번호 (UPnP 로 공유기에 포트를 열었을 때 · "" = 없음) */
static int UPNP_GEN;                   /* 방을 다시 열면 늘어남 (늦게 끝난 UPnP 를 버림) */
static void rlCloseAll(void); static void hpPump(void); static void gcPump(void);

/* ---- WebRTC DataChannel (코드 교환) — wasm = 브라우저 RTCPeerConnection (jbw.mjs 의 jbwr) · EXE = libdatachannel (rtc.c) ----
 *   new(먼저 = 1 · 답 = 0, STUN) → 번호 · remote(번호, SDP) · local(번호, 글자, n) = 내 SDP (후보를 다 모은 뒤 · 아직이면 -1 · 실패 -2)
 *   state = 0 이어지는 중 · 1 열림 · 2 닫힘 · send · peek · recv · close 는 WebSocket 과 같은 뜻 */
int lm_rtc_new(int offerer, const char *stun); int lm_rtc_remote(int id, const char *sdp); int lm_rtc_local(int id, char *out, int n);
int lm_rtc_state(int id); int lm_rtc_send(int id, const char *s, int n); int lm_rtc_peek(int id); int lm_rtc_recv(int id, char *buf, int n); void lm_rtc_close(int id);
#define LM_STUN "stun:stun.l.google.com:19302,stun:stun.cloudflare.com:3478,stun:stun1.l.google.com:19302"   /* 공개 STUN 여러 곳 (쉼표) — 바깥에서 보이는 내 주소만 알려 줌 (데이터는 지나가지 않음) · 한 곳이 막혀도 됨 */

/* ---- 연결: 양수 = WebSocket (일련번호) · 음수 = DataChannel (코드 교환) ---- */
static int lkSend(int l, const char *s) { return l > 0 ? jdh_ws_send(l, s, (int)strlen(s), 1) : l < 0 ? lm_rtc_send(-l, s, (int)strlen(s)) : 0; }
static int lkState(int l) { return l > 0 ? jdh_ws_state(l) : l < 0 ? lm_rtc_state(-l) : 2; }
static char *lkRecv(int l) {
    if (!l) return NULL;
    int n = l > 0 ? jdh_ws_peek(l) : lm_rtc_peek(-l); if (n < 0) return NULL;
    char *b = malloc((size_t)n + 1); int got = l > 0 ? jdh_ws_recv(l, b, n) : lm_rtc_recv(-l, b, n); b[got > 0 ? got : 0] = 0; return b;
}
static void lkClose(int l) { if (l > 0) jdh_ws_close(l); else if (l < 0) lm_rtc_close(-l); }
static int lmListen(int port) {
#ifdef JB_WASM
    return jbwl_listen(port);
#else
    int s = jdh_srv_listen(port, 0); if (s > 0) jdh_srv_limit(s, 0, 30);   /* 한 곳에서 1 초에 30 번까지 접속 */
    return s;   /* 모든 주소 (같은 네트워크의 휴대폰 등 · 처음이면 방화벽이 물을 수 있음) */
#endif
}
static int lmAccept(int s) {
#ifdef JB_WASM
    return jbwl_accept(s);
#else
    for (int r; (r = jdh_srv_next(s)); ) { const char *b = "Locmitt"; jdh_req_respond(r, 426, "Content-Type: text/plain", b, (int)strlen(b)); }   /* HTTP 는 받지 않음 */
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
    long long L = json ? (long long)strlen(json) : 1; int cut = 0;
    while (cut < NQ && (NQ - cut >= 10000 || QB + L > LM_QBYTES)) { QB -= (long long)strlen(Q[cut].json); free(Q[cut].kind); free(Q[cut].json); cut++; }   /* 아무도 꺼내지 않으면 오래된 것부터 버림 */
    if (cut) { memmove(Q, Q + cut, sizeof(LQ) * (NQ - cut)); NQ -= cut; }
    QB += L;
    Q = realloc(Q, sizeof(LQ) * (NQ + 1)); Q[NQ].kind = strdup(kind); Q[NQ].from = from; Q[NQ].json = strdup(json ? json : "0"); NQ++;
}
static void qclear(void) { for (int i = 0; i < NQ; i++) { free(Q[i].kind); free(Q[i].json); } NQ = 0; QB = 0; }
static void memAdd(int id) { for (int i = 0; i < NMEM; i++) if (MEM[i] == id) return; if (NMEM < LM_MAXP) MEM[NMEM++] = id; }
static void memDel(int id) { for (int i = 0; i < NMEM; i++) if (MEM[i] == id) { memmove(MEM + i, MEM + i + 1, sizeof(int) * (NMEM - i - 1)); NMEM--; return; } }
static char *fmtS(const char *f, ...) { va_list a; va_start(a, f); int n = vsnprintf(NULL, 0, f, a); va_end(a); char *o = malloc((size_t)n + 1); va_start(a, f); vsnprintf(o, (size_t)n + 1, f, a); va_end(a); return o; }

/* ---- 방장 ---- */
static void hostBcast(const char *m, int except) { for (int k = 0; k < NG; k++) if (G[k].hello == 1 && G[k].id != except) lkSend(G[k].link, m); }
/* 일련번호의 PIN 은 12 비트라 마구 넣어 보면 금방 맞음 → 보낸 곳 (IP) 마다 5 번까지 바로 · 그 뒤로는 틀릴 때마다 기다림이 두 배 (1 초 ~ 60 초) · 10 분 조용하면 잊음 */
typedef struct { char ip[64]; int bad; long long until, last; } PTry;
static PTry PT[64]; static int NPT;
static void lkIp(int l, char *o, int n) {   /* 보낸 곳 (포트 없이) · 모르면 "" (휴대폰 방장 · 짧은 코드) */
    o[0] = 0;
#ifndef JB_WASM
    if (l > 0) { char a[96] = ""; jdh_req_info(l, 3, a, sizeof a); char *c = strrchr(a, ':'); if (c) *c = 0; snprintf(o, (size_t)n, "%s", a); }
#else
    (void)l; (void)n;
#endif
}
static PTry *pinTry(int link) {
    char ip[64]; lkIp(link, ip, sizeof ip); long long now = peer_ms(); int old = 0;
    for (int i = 0; i < NPT; i++) { if (!strcmp(PT[i].ip, ip)) { if (now - PT[i].last > 600000) PT[i].bad = 0; return &PT[i]; } if (PT[i].last < PT[old].last) old = i; }
    PTry *p = &PT[NPT < 64 ? NPT++ : old]; memset(p, 0, sizeof *p); snprintf(p->ip, sizeof p->ip, "%s", ip); p->last = now; return p;
}
static void hostMsg(LG *g, const char *m) {
    char *t = peer_jstr(m, "t"); if (!t) return;
    if (g->hello == 0 && !strcmp(t, "hello")) {
        char *pin = peer_jfield(m, "pin"), *game = peer_jstr(m, "game");
        PTry *pt = g->link > 0 ? pinTry(g->link) : NULL; long long now = peer_ms();   /* 짧은 코드로 온 연결은 이미 50 비트 코드를 앎 */
        int badPin = !pin || (unsigned)strtoul(pin, NULL, 10) != PIN, wait = pt && now < pt->until;
        if (badPin && pt && !wait) { pt->last = now; if (++pt->bad >= 5) pt->until = now + (pt->bad >= 11 ? 60000 : 1000ll << (pt->bad - 5)); }
        const char *why = wait ? "slow" : badPin ? "pin" : !game || strcmp(game, GAME) ? "game" : NMEM >= MAXP ? "full" : NULL;
        if (why) { char *d = fmtS("{\"t\":\"deny\",\"why\":\"%s\"}", why); lkSend(g->link, d); free(d); g->hello = -1; g->t0 = peer_ms(); }
        else {
            g->hello = 1; g->id = ++NEXTID; memAdd(g->id);
            size_t cap = 64 + NMEM * 12; char *pl = malloc(cap); pl[0] = 0;
            for (int i = 0; i < NMEM; i++) { char b[16]; snprintf(b, sizeof b, "%s%d", i ? "," : "", MEM[i]); strcat(pl, b); }
            char *w = fmtS("{\"t\":\"welcome\",\"me\":%d,\"max\":%d,\"peers\":[%s]}", g->id, MAXP, pl); lkSend(g->link, w); free(w); free(pl);
            char *j = fmtS("{\"t\":\"join\",\"p\":%d}", g->id); hostBcast(j, g->id); free(j);
            qpush("join", g->id, "0");
        }
        free(pin); free(game);
    } else if (g->hello == 1 && !strcmp(t, "msg")) {
        char *to = peer_jfield(m, "to"), *v = peer_jfield(m, "v"), *sk = peer_jfield(m, "skip"); int tn = to ? atoi(to) : 0;
        int skip[LM_MAXP], ns = 0;   /* 보낸 사람이 바로 (참가자끼리) 보낸 번호 — 방장은 그들에게 다시 전하지 않음 */
        if (sk) for (char *p = sk; *p && ns < LM_MAXP; ) { if (*p >= '0' && *p <= '9') skip[ns++] = (int)strtol(p, &p, 10); else p++; }
        if (peer_jok(v)) {   /* 온전한 값만 받고 전함 */
            if (tn == 0 || tn == ME) qpush("msg", g->id, v);
            if (tn != ME) { char *o = fmtS("{\"t\":\"msg\",\"from\":%d,\"v\":%s}", g->id, v);
                for (int k = 0; k < NG; k++) { if (G[k].hello != 1 || G[k].id == g->id || (tn && G[k].id != tn)) continue; int sk2 = 0; for (int q = 0; q < ns; q++) if (skip[q] == G[k].id) sk2 = 1; if (!sk2) lkSend(G[k].link, o); }
                free(o); }
        }
        free(to); free(v); free(sk);
    } else if (g->hello == 1 && !strcmp(t, "sig")) {   /* 참가자끼리 바로 이을 때의 코드 — 받을 사람에게 그대로 전함 */
        char *to = peer_jfield(m, "to"), *k = peer_jfield(m, "k"), *cd = peer_jfield(m, "c"); int tn = to ? atoi(to) : 0;
        if (k && cd && k[0] == '"' && cd[0] == '"' && peer_jok(k) && peer_jok(cd)) { char *o = fmtS("{\"t\":\"sig\",\"from\":%d,\"k\":%s,\"c\":%s}", g->id, k, cd); for (int q = 0; q < NG; q++) if (G[q].hello == 1 && G[q].id == tn) lkSend(G[q].link, o); free(o); }
        free(to); free(k); free(cd);
    } else if (!strcmp(t, "ping")) { char *v = peer_jfield(m, "v"); char *o = fmtS("{\"t\":\"pong\",\"v\":%s}", peer_jok(v) ? v : "0"); lkSend(g->link, o); free(o); free(v); }
    free(t);
}
static void hostPump(void) {
    long long now = peer_ms();
    hpPump();   /* 짧은 코드: 중계로 온 참가자 */
    for (int w; SRV > 0 && (w = lmAccept(SRV)); ) {
        char ip[64], b[64]; lkIp(w, ip, sizeof ip); int same = 0, old = -1;   /* 인사 없이 자리만 잡는 접속: 한 곳에서 8 개까지 · 넘치거나 자리가 없으면 가장 오래된 것부터 끊음 */
        for (int i = 0; i < NG; i++) if (G[i].hello != 1) { lkIp(G[i].link, b, sizeof b); int s = !strcmp(ip, b); same += s; if ((s || NG >= LM_MAXP + 8) && (old < 0 || G[i].t0 < G[old].t0)) old = i; }
        if (old >= 0 && (same >= 8 || NG >= LM_MAXP + 8)) { lkClose(G[old].link); memmove(G + old, G + old + 1, sizeof(LG) * (NG - old - 1)); NG--; }
        if (NG >= LM_MAXP + 8) { lkClose(w); continue; }
        G[NG].id = 0; G[NG].link = w; G[NG].hello = 0; G[NG].t0 = now; NG++; }
    for (int i = 0; i < NG; i++) {
        LG *g = &G[i];
        for (char *m; g->hello >= 0 && (m = lkRecv(g->link)); free(m)) hostMsg(g, m);
        int s = lkState(g->link);
        int dead = s >= 2 || s < 0 || (g->hello == 0 && now - g->t0 > 10000) || (g->hello < 0 && now - g->t0 > 1000);
        if (!dead) continue;
        lkClose(g->link);
        if (g->hello == 1) { memDel(g->id); char *j = fmtS("{\"t\":\"left\",\"p\":%d}", g->id); int id = g->id; G[i] = G[--NG]; hostBcast(j, 0); free(j); qpush("leave", id, "0"); i--; continue; }
        G[i--] = G[--NG];
    }
}
/* ---- 참가자끼리 바로 (방장이 다리를 놓음 · WebRTC) — 안 되면 (중계 서버 없음 · 15초) 계속 방장을 거침
 *   번호가 작은 쪽이 먼저 (새로 들어온 사람의 "join" 을 받은 참가자들) · 코드는 방장을 거쳐 {"t":"sig","to":n,"k":"offer|answer","c":"LM…"}
 *   열린 뒤: 그 사람에게 가는 것은 바로 · 모두에게 보낼 때는 바로 보낸 번호를 방장에게 "skip" 으로 알림 (두 번 받지 않게) · 차례는 바뀔 수 있음 */
static char *sdpPack(const char *sdp, int kind, int slot); static char *sdpUnpack(const char *code, int *kind, int *slot, uint32_t *game, unsigned *pin);
typedef struct { int id, rtc, st; long long t0; } DL;   /* st: 1 먼저 (내 코드를 모으는 중) · 2 답 (모으는 중) · 3 열리기를 기다림 · 4 열림 */
static DL D[LM_MAXP]; static int ND;
static int dlFind(int id) { for (int i = 0; i < ND; i++) if (D[i].id == id) return i; return -1; }
static void dlDrop(int i) { lm_rtc_close(D[i].rtc); D[i] = D[--ND]; }
static void dlClear(void) { while (ND) dlDrop(0); }
static int dlOff(void) { const char *e = getenv("JDH_LOCMITT_NODIRECT"); return e && *e == '1'; }   /* 시험: 늘 방장을 거침 */
static void dlStart(int id) {
    if (dlOff() || id <= ME || id == 1 || dlFind(id) >= 0 || ND >= LM_MAXP) return;
    int r = lm_rtc_new(1, LM_STUN); if (r <= 0) return;   /* WebRTC 가 없는 판 (EXE 에 라이브러리 없음) 이면 방장을 거침 */
    D[ND].id = id; D[ND].rtc = r; D[ND].st = 1; D[ND].t0 = peer_ms(); ND++;
}
static void dlSig(int from, const char *k, const char *code) {
    int kind, slot; uint32_t g; unsigned pin; char *sdp = sdpUnpack(code, &kind, &slot, &g, &pin); if (!sdp) return;
    int i = dlFind(from);
    if (!strcmp(k, "offer") && !dlOff()) {
        if (i >= 0) dlDrop(i);
        int r = lm_rtc_new(0, LM_STUN);
        if (r > 0 && lm_rtc_remote(r, sdp) && ND < LM_MAXP) { D[ND].id = from; D[ND].rtc = r; D[ND].st = 2; D[ND].t0 = peer_ms(); ND++; }
        else if (r > 0) lm_rtc_close(r);
    } else if (!strcmp(k, "answer") && i >= 0 && D[i].st == 3) lm_rtc_remote(D[i].rtc, sdp);
    free(sdp);
}
static void dlPump(void) {
    long long now = peer_ms();
    for (int i = 0; i < ND; i++) {
        DL *d = &D[i];
        if (d->st == 1 || d->st == 2) {
            char buf[8192]; int r = lm_rtc_local(d->rtc, buf, sizeof buf);
            if (r > 0) { buf[r < (int)sizeof buf ? r : (int)sizeof buf - 1] = 0; char *code = sdpPack(buf, d->st == 1 ? 1 : 2, 0);
                if (code) { char *o = fmtS("{\"t\":\"sig\",\"to\":%d,\"k\":\"%s\",\"c\":\"%s\"}", d->id, d->st == 1 ? "offer" : "answer", code); lkSend(LINK, o); free(o); free(code); d->st = 3; }
                else { dlDrop(i--); continue; } }
            else if (r == -2) { dlDrop(i--); continue; }
        }
        int s = lm_rtc_state(d->rtc);
        if (d->st == 3 && s == 1) d->st = 4;
        if (d->st == 4) for (char *m; (m = lkRecv(-d->rtc)); free(m)) {   /* 바로 온 것 — 보낸 번호는 이 연결의 번호 */
            char *t = peer_jstr(m, "t"), *v = peer_jfield(m, "v");
            if (t && !strcmp(t, "msg") && peer_jok(v)) qpush("msg", d->id, v);
            free(t); free(v);
        }
        if (s >= 2 || s < 0 || (d->st < 4 && now - d->t0 > 15000)) dlDrop(i--);
    }
}
static int dlOpen(int id) { int i = dlFind(id); return i >= 0 && D[i].st == 4 && lm_rtc_state(D[i].rtc) == 1; }
/* ---- 참가자 ---- */
static void guestMsg(const char *m) {
    char *t = peer_jstr(m, "t"); if (!t) return;
    if (!strcmp(t, "welcome")) {
        char *me = peer_jfield(m, "me"), *mx = peer_jfield(m, "max"), *pl = peer_jfield(m, "peers");
        ME = me ? atoi(me) : 0; MAXP = mx ? atoi(mx) : 0; NMEM = 0;
        if (pl) for (char *p = pl; *p; ) { if (*p >= '0' && *p <= '9') { memAdd((int)strtol(p, &p, 10)); } else p++; }
        GST = 1; free(me); free(mx); free(pl);
    } else if (!strcmp(t, "deny")) { char *w = peer_jstr(m, "why"); snprintf(DENY, sizeof DENY, "%s", w ? w : "?"); free(w); GST = 3; }
    else if (!strcmp(t, "join") || !strcmp(t, "left")) {
        char *p = peer_jfield(m, "p"); int id = p ? atoi(p) : 0; free(p);
        if (t[0] == 'j') { memAdd(id); qpush("join", id, "0"); dlStart(id); } else { memDel(id); int i = dlFind(id); if (i >= 0) dlDrop(i); qpush("leave", id, "0"); }
    } else if (!strcmp(t, "sig")) {
        char *f = peer_jfield(m, "from"), *k = peer_jstr(m, "k"), *cd = peer_jstr(m, "c");
        if (f && k && cd) dlSig(atoi(f), k, cd);
        free(f); free(k); free(cd);
    } else if (!strcmp(t, "msg")) {
        char *f = peer_jfield(m, "from"), *v = peer_jfield(m, "v");
        if (peer_jok(v)) qpush("msg", f ? atoi(f) : 0, v);
        free(f); free(v);
    }
    free(t);
}
static void guestPump(void) {
    gcPump();   /* 짧은 코드: 중계로 방장과 연결 정보를 주고받음 */
    if (GST >= 2) return;
    int s = lkState(LINK);
    if (s == 1 && !HELLO) { char *h = fmtS("{\"t\":\"hello\",\"v\":1,\"pin\":%u,\"game\":\"%s\"}", PIN, GAME); lkSend(LINK, h); free(h); HELLO = 1; }
    for (char *m; GST < 2 && (m = lkRecv(LINK)); free(m)) guestMsg(m);
    if (GST == 1) dlPump();
    if (GST < 2 && (s >= 2 || s < 0)) { if (GST == 1) qpush("end", 0, "0"); GST = 2; NMEM = 0; }
    if (GST >= 2) { lkClose(LINK); LINK = 0; dlClear(); }
}
static void pumpL(void) { if (ROLE == 1) hostPump(); else if (ROLE == 2) guestPump(); }
void lm_tick(void) { if (!ROLE) return; pthread_mutex_lock(&LMU); pumpL(); pthread_mutex_unlock(&LMU); }   /* wasm: 차례마다 (wasm.c 의 jbw_next) */
#ifndef JB_WASM
static void *pumpThread(void *a) {
    (void)a;
    for (;;) {
        pthread_mutex_lock(&LMU); pumpL(); pthread_mutex_unlock(&LMU);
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
    if (THR) return; THR = 1; pthread_t th; pthread_create(&th, NULL, pumpThread, NULL); pthread_detach(th);
#endif
}
static int WASIN;   /* 방에 있다가 나왔음 */
static void closeAll(void) {
    rlCloseAll();
    UPNP_GEN++;
#ifndef JB_WASM
    if (NETSERIAL[0]) { pthread_t th; if (pthread_create(&th, NULL, unmapThread, NULL) == 0) pthread_detach(th); }   /* 공유기의 포트를 닫음 (기다리지 않음) */
#endif
    NETSERIAL[0] = 0;
    if (ROLE == 1) { for (int k = 0; k < NG; k++) lkClose(G[k].link); NG = 0; if (SRV > 0) lmUnlisten(SRV); SRV = 0; }
    if (ROLE == 2) { lkClose(LINK); LINK = 0; dlClear(); }
    if (ROLE) WASIN = 1;
    ROLE = 0; ME = 0; NMEM = 0; SERIAL[0] = 0; GST = 0; HELLO = 0; DENY[0] = 0; qclear();
}
void lm_close_all(void) { pthread_mutex_lock(&LMU); closeAll(); pthread_mutex_unlock(&LMU); }

/* ---- UPnP (EXE 만 · upnp.c): 공유기에 방의 포트를 열어 인터넷에서도 일련번호로 (lm.netSerial) — 뒤에서 (방 열기는 기다리지 않음) ---- */
#ifndef JB_WASM
unsigned upnp_map(int port, const char *lan, char *why, int wn); void upnp_unmap(void);
static int serialMake(unsigned ip, int port, unsigned pin, char *out, int n);
typedef struct { int port, gen; char lan[64]; } UpArg;
static void *upnpThread(void *a) {
    UpArg *u = a; char why[160]; unsigned pub = upnp_map(u->port, u->lan, why, sizeof why);
    pthread_mutex_lock(&LMU);
    if (u->gen == UPNP_GEN && ROLE == 1 && SRV > 0) {
        if (pub && serialMake(pub, u->port, PIN, NETSERIAL, sizeof NETSERIAL)) rt_sys("⇄ Locmitt 공유기에 포트 %d 을(를) 열었습니다 — 인터넷용 일련번호 %s (%u.%u.%u.%u)", u->port, NETSERIAL, pub >> 24, (pub >> 16) & 255, (pub >> 8) & 255, pub & 255);
        else rt_sys("⇄ Locmitt 인터넷용 일련번호를 만들지 못했습니다 — %s (같은 네트워크 일련번호 · 짧은 코드는 그대로)", why);
    } else if (pub) upnp_unmap();
    pthread_mutex_unlock(&LMU); free(u); return NULL;
}
static void *unmapThread(void *a) { (void)a; upnp_unmap(); return NULL; }
#endif
/* ---- 일련번호: 방장의 같은 네트워크 주소 (사설 IPv4) · 포트 · 방 PIN 을 수 하나로 ----
 *   끝 2비트 = 주소 종류 (0 = 192.168.c.d · 1 = 172.16~31.x.y · 2 = 10.x.y.z · 3 = 공인 주소 32비트 (UPnP · lm.netSerial) · 0 이면 127.0.0.1 (이 PC · 시험)) · 다음 12비트 = PIN
 *   다음 1비트 = 기본 포트 (7350) 가 아님 → 4비트 (7350 + 0 ~ 15) · 나머지 = 주소 (16 · 20 · 24비트) → 192.168 = 10자리 이하 · 172.16 = 11 · 10.x = 12 */
static int serialMake(unsigned ip, int port, unsigned pin, char *out, int n) {
    unsigned a = ip >> 24, b = (ip >> 16) & 255, c = (ip >> 8) & 255, d = ip & 255; uint64_t N; int type;
    if (ip == 0x7f000001u) { type = 3; N = 0; }   /* 이 PC (시험) */
    else if (a == 192 && b == 168) { type = 0; N = (c << 8) | d; }
    else if (a == 172 && (b & 0xf0) == 16) { type = 1; N = ((uint64_t)(b & 15) << 16) | (c << 8) | d; }
    else if (a == 10) { type = 2; N = ((uint64_t)b << 16) | (c << 8) | d; }
    else if (a && a < 224) { type = 3; N = ip; }   /* 공인 주소 (UPnP 로 공유기에 포트를 연 방장 · lm.netSerial · 16자리 이하) */
    else return 0;
    if (port < LM_PORT || port > LM_PORT + 15) return 0;
    if (port != LM_PORT) N = (((N << 4) | (unsigned)(port - LM_PORT)) << 1) | 1; else N <<= 1;
    N = (((N << 12) | (pin & 4095)) << 2) | (unsigned)type;
    char dg[24]; snprintf(dg, sizeof dg, "%llu", (unsigned long long)N);
    int L = (int)strlen(dg), w = 0;   /* 뒤에서부터 4자리씩 - 로 나눔 (예: 12-3456-7890) */
    for (int i = 0; i < L && w < n - 2; i++) { if (i && (L - i) % 4 == 0) out[w++] = '-'; out[w++] = dg[i]; }
    out[w] = 0; return 1;
}
static int serialRead(const char *s, unsigned *ip, int *port, unsigned *pin) {
    uint64_t N = 0; int nd = 0;
    for (const char *p = s; *p; p++) { if (*p >= '0' && *p <= '9') { if (++nd > 19) return 0; N = N * 10 + (uint64_t)(*p - '0'); } else if (*p != '-' && *p != ' ') return 0; }
    if (nd < 1) return 0;
    int type = (int)(N & 3); N >>= 2; *pin = (unsigned)(N & 4095); N >>= 12;
    int pf = (int)(N & 1); N >>= 1; *port = LM_PORT; if (pf) { *port = LM_PORT + (int)(N & 15); N >>= 4; }
    if (type == 3) { if (N >> 32) return 0; *ip = N ? (unsigned)N : 0x7f000001u; }
    else if (type == 0) { if (N >> 16) return 0; *ip = (192u << 24) | (168u << 16) | (unsigned)N; }
    else if (type == 1) { if (N >> 20) return 0; *ip = (172u << 24) | ((16u | (unsigned)(N >> 16)) << 16) | (unsigned)(N & 0xffff); }
    else { if (N >> 24) return 0; *ip = (10u << 24) | (unsigned)N; }
    return 1;
}
static unsigned ipParse0(const char *s);
static int ipPrivate(unsigned a) { return (a >> 16) == 0xc0a8 || (a >> 20) == 0xac1 || (a >> 24) == 10; }
#ifndef JB_WASM
/* 이 PC 의 사설 IPv4 (같은 네트워크 · 공유기 · 와이파이) — 먼저 바깥 길로 고른 주소 (peer.c) · 사설이 아니면 기기의 주소들 중에서 (192.168 → 10 → 172.16) */
static unsigned lanPrivate(char *ip, int n) {
    peer_lan_addr(ip, n); unsigned a = ipParse0(ip); if (a && ipPrivate(a)) return a;
    unsigned best = 0; int rank = 9;
#define CONSIDER(x) do { unsigned v_ = (x); int r_ = (v_ >> 16) == 0xc0a8 ? 0 : (v_ >> 24) == 10 ? 1 : (v_ >> 20) == 0xac1 ? 2 : 9; if (r_ < rank) { rank = r_; best = v_; } } while (0)
#ifdef _WIN32
    char hn[256]; struct addrinfo hints, *res = NULL; memset(&hints, 0, sizeof hints); hints.ai_family = AF_INET;
    if (gethostname(hn, sizeof hn) == 0 && getaddrinfo(hn, NULL, &hints, &res) == 0) { for (struct addrinfo *p = res; p; p = p->ai_next) CONSIDER(ntohl(((struct sockaddr_in *)p->ai_addr)->sin_addr.s_addr)); freeaddrinfo(res); }
#else
    struct ifaddrs *ifs = NULL;
    if (getifaddrs(&ifs) == 0) { for (struct ifaddrs *p = ifs; p; p = p->ifa_next) if (p->ifa_addr && p->ifa_addr->sa_family == AF_INET) CONSIDER(ntohl(((struct sockaddr_in *)p->ifa_addr)->sin_addr.s_addr)); freeifaddrs(ifs); }
#endif
#undef CONSIDER
    if (best) snprintf(ip, n, "%u.%u.%u.%u", best >> 24, (best >> 16) & 255, (best >> 8) & 255, best & 255);
    return best;
}
#endif
static unsigned ipParse0(const char *s) { unsigned a, b, c, d; if (sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return 0; return (a << 24) | (b << 16) | (c << 8) | d; }
static unsigned ipParse(const char *s) { unsigned a, b, c, d; if (sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return 0; return (a << 24) | (b << 16) | (c << 8) | d; }
static void gameHash(void) {   /* 같은 게임인지 — 프로젝트 이름의 FNV-1a */
    uint32_t h = 2166136261u; for (const char *p = P.name ? P.name : ""; *p; p++) { h ^= (unsigned char)*p; h *= 16777619u; }
    snprintf(GAME, sizeof GAME, "%08x", h);
}
static void randBytes(unsigned char *b, int n);
static unsigned rnd12(void) { unsigned char b[2]; randBytes(b, 2); return (b[0] << 8 | b[1]) & 4095; }

/* ---- 명령 ---- */
#define LRT(n, ...) do { pthread_mutex_unlock(&LMU); RT(n, __VA_ARGS__); } while (0)
static int sleepT(Env *env, Node *c) { extern int rt_peer_sleep(double ms, Env *env, Node *c); pthread_mutex_unlock(&LMU); int r = rt_peer_sleep(8, env, c); pthread_mutex_lock(&LMU); return r; }
/* ---- 코드: 내 SDP 의 꼭 필요한 것만 (ICE 이름 · 비밀번호 · DTLS 지문 · 후보) 묶어 base64url — 받는 쪽이 같은 꼴의 SDP 로 다시 만듦 (EXE · 브라우저 같은 C 코드)
 *   "LM" + base64url( 종류 (1 먼저 · 2 답) · 자리 · 게임 4 · PIN 2 · ufrag (길이 · 글자) · pwd · 지문 32 · 후보 수 · (종류 · 주소 4/16 · 포트 2)… )
 *   후보 종류: 아래 2비트 = host · srflx (STUN 이 알려 준 바깥 주소) · 다음 2비트 = IPv4 · IPv6 · mDNS (브라우저가 숨긴 이름 xxxxxxxx-….local) */
static const char B64U[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static char *b64u(const unsigned char *b, int n) {
    char *o = malloc((size_t)n * 4 / 3 + 8), *w = o;
    for (int i = 0; i < n; i += 3) {
        unsigned v = (unsigned)b[i] << 16 | (i + 1 < n ? (unsigned)b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
        *w++ = B64U[v >> 18 & 63]; *w++ = B64U[v >> 12 & 63]; if (i + 1 < n) *w++ = B64U[v >> 6 & 63]; if (i + 2 < n) *w++ = B64U[v & 63];
    }
    *w = 0; return o;
}
static int unb64u(const char *s, unsigned char *out, int cap) {
    unsigned v = 0; int bits = 0, n = 0;
    for (; *s; s++) {
        const char *q = strchr(B64U, *s); if (*s == '=' || *s == ' ' || *s == '\n' || *s == '\r' || *s == '\t') continue; if (!q) return -1;
        v = v << 6 | (unsigned)(q - B64U); bits += 6; if (bits >= 8) { bits -= 8; if (n >= cap) return -1; out[n++] = (unsigned char)(v >> bits); }
    }
    return n;
}
static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static const char *sdpAttr(const char *sdp, const char *key, int *len) {   /* "a=key:" 의 값 (줄 끝까지) */
    size_t kl = strlen(key);
    for (const char *p = sdp; p && *p; ) {
        if (!strncmp(p, "a=", 2) && !strncmp(p + 2, key, kl) && p[2 + kl] == ':') { const char *v = p + 3 + kl; *len = (int)strcspn(v, "\r\n"); return v; }
        p = strchr(p, '\n'); if (p) p++;
    }
    return NULL;
}
static int ip6Parse(const char *s, unsigned char o[16]) {   /* "2001:db8::1" → 16바이트 (IPv4 꼬리 · 범위 (%) 는 받지 않음) */
    unsigned short w[8]; int n = 0, gap = -1; const char *p = s;
    if (p[0] == ':' && p[1] == ':') { gap = 0; p += 2; }
    while (*p && n < 8) {
        unsigned v = 0; int d = 0; while (hexv(*p) >= 0 && d < 4) { v = v << 4 | (unsigned)hexv(*p); p++; d++; }
        if (!d) return 0; w[n++] = (unsigned short)v;
        if (*p == ':' && p[1] == ':') { if (gap >= 0) return 0; gap = n; p += 2; }
        else if (*p == ':') { p++; if (!*p) return 0; }
        else if (*p) return 0;
    }
    if (*p || (gap < 0 && n != 8) || (gap >= 0 && n > 7)) return 0;
    unsigned short f[8] = {0}; int z = gap < 0 ? 0 : 8 - n;
    for (int i = 0, k = 0; i < 8; i++) { if (gap >= 0 && i == gap) { i += z - 1; continue; } f[i] = w[k++]; }
    for (int i = 0; i < 8; i++) { o[i * 2] = (unsigned char)(f[i] >> 8); o[i * 2 + 1] = (unsigned char)f[i]; }
    return 1;
}
static char *sdpPack(const char *sdp, int kind, int slot) {
    unsigned char b[512]; int n = 0, L;
    b[n++] = (unsigned char)kind; b[n++] = (unsigned char)slot;
    uint32_t g = (uint32_t)strtoul(GAME, NULL, 16); b[n++] = g >> 24; b[n++] = g >> 16; b[n++] = g >> 8; b[n++] = g; b[n++] = PIN >> 8; b[n++] = PIN & 255;
    const char *u = sdpAttr(sdp, "ice-ufrag", &L); if (!u || L < 1 || L > 255) return NULL; b[n++] = (unsigned char)L; memcpy(b + n, u, L); n += L;
    const char *pw = sdpAttr(sdp, "ice-pwd", &L); if (!pw || L < 1 || L > 255) return NULL; b[n++] = (unsigned char)L; memcpy(b + n, pw, L); n += L;
    const char *fp = sdpAttr(sdp, "fingerprint", &L); if (!fp || strncmp(fp, "sha-256 ", 8)) return NULL;
    { const char *h = fp + 8; for (int i = 0; i < 32; i++) { int a = hexv(h[0]), c = a >= 0 ? hexv(h[1]) : -1; if (a < 0 || c < 0) return NULL; b[n++] = (unsigned char)(a << 4 | c); h += 2; if (*h == ':') h++; } }
    int ci = n++, nc = 0;
    for (const char *p = sdp; p && *p && nc < 10; ) {   /* a=candidate:기초 1 udp 우선 주소 포트 typ 종류 … (부품 1 · udp · host / srflx 만 · IPv4 · IPv6 (휴대폰 통신망은 IPv6 끼리면 NAT 없이 바로) · mDNS) */
        if (!strncmp(p, "a=candidate:", 12)) {
            char fd[64], tr[16], ad[80], ty[16]; unsigned comp, prio, port;
            if (sscanf(p + 12, "%63s %u %15s %u %79s %u typ %15s", fd, &comp, tr, &prio, ad, &port, ty) == 7 && comp == 1 && (!strcmp(tr, "udp") || !strcmp(tr, "UDP")) && port < 65536) {
                int t = !strcmp(ty, "host") ? 0 : !strcmp(ty, "srflx") ? 1 : -1; unsigned char ab[16]; int at = -1;
                unsigned a1, a2, a3, a4;
                if (t >= 0 && sscanf(ad, "%u.%u.%u.%u", &a1, &a2, &a3, &a4) == 4 && !strchr(ad, ':') && strlen(ad) <= 15) { at = 0; ab[0] = a1; ab[1] = a2; ab[2] = a3; ab[3] = a4; }
                else if (t >= 0 && strchr(ad, ':') && ip6Parse(ad, ab) && !(ab[0] == 0xfe && (ab[1] & 0xc0) == 0x80)) at = 1;   /* IPv6 (fe80 링크 로컬은 뺌) */
                else if (t >= 0 && strlen(ad) == 42 && !strcmp(ad + 36, ".local")) {   /* mDNS: 8-4-4-4-12 hex */
                    int k = 0, ok = 1; for (int i = 0; i < 36 && ok; i++) { if (i == 8 || i == 13 || i == 18 || i == 23) { ok = ad[i] == '-'; continue; } int h1 = hexv(ad[i]), h2 = hexv(ad[i + 1]); if (h1 < 0 || h2 < 0) ok = 0; else { ab[k++] = (unsigned char)(h1 << 4 | h2); i++; } }
                    if (ok && k == 16) at = 2;
                }
                if (at >= 0 && n + 19 < (int)sizeof b) { b[n++] = (unsigned char)(t | at << 2); memcpy(b + n, ab, at ? 16 : 4); n += at ? 16 : 4; b[n++] = port >> 8; b[n++] = port & 255; nc++; }
            }
        }
        p = strchr(p, '\n'); if (p) p++;
    }
    b[ci] = (unsigned char)nc;
    char *e = b64u(b, n), *o = fmtS("LM%s", e); free(e); return o;
}
static char *sdpUnpack(const char *code, int *kind, int *slot, uint32_t *game, unsigned *pin) {
    while (*code == ' ' || *code == '\n' || *code == '\r' || *code == '\t') code++;
    if (code[0] != 'L' || code[1] != 'M') return NULL;
    unsigned char b[512]; int n = unb64u(code + 2, b, sizeof b), i = 0; if (n < 8 + 2 + 32 + 1) return NULL;
    *kind = b[i++]; *slot = b[i++]; *game = (uint32_t)b[i] << 24 | (uint32_t)b[i + 1] << 16 | (uint32_t)b[i + 2] << 8 | b[i + 3]; i += 4; *pin = (unsigned)b[i] << 8 | b[i + 1]; i += 2;
    char uf[256], pw[256], fp[100]; int L = b[i++]; if (i + L > n) return NULL; memcpy(uf, b + i, L); uf[L] = 0; i += L;
    L = b[i++]; if (i + L > n) return NULL; memcpy(pw, b + i, L); pw[L] = 0; i += L;
    for (const char *q = uf; *q; q++) if (!isalnum((unsigned char)*q) && !strchr("+/-_=", *q)) return NULL;   /* 줄 바꿈으로 다른 줄을 끼워 넣지 못하게 */
    for (const char *q = pw; *q; q++) if (!isalnum((unsigned char)*q) && !strchr("+/-_=", *q)) return NULL;
    if (i + 33 > n) return NULL; { char *w = fp; for (int k = 0; k < 32; k++) w += sprintf(w, "%s%02X", k ? ":" : "", b[i + k]); } i += 32;
    int nc = b[i++];
    char *sdp = fmtS("v=0\r\no=- %u 2 IN IP4 127.0.0.1\r\ns=-\r\nt=0 0\r\na=group:BUNDLE 0\r\na=msid-semantic: WMS\r\nm=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\nc=IN IP4 0.0.0.0\r\n"
        "a=ice-ufrag:%s\r\na=ice-pwd:%s\r\na=ice-options:trickle\r\na=fingerprint:sha-256 %s\r\na=setup:%s\r\na=mid:0\r\na=sctp-port:5000\r\na=max-message-size:262144\r\n",
        (unsigned)(peer_ms() & 0x7fffffff), uf, pw, fp, *kind == 1 ? "actpass" : "active");
    for (int k = 0; k < nc; k++) {
        if (i + 1 > n) { free(sdp); return NULL; }
        int f = b[i++], t = f & 3, at = f >> 2 & 3, al = at ? 16 : 4; if (i + al + 2 > n) { free(sdp); return NULL; }
        char ad[64];
        if (at == 0) snprintf(ad, sizeof ad, "%u.%u.%u.%u", b[i], b[i + 1], b[i + 2], b[i + 3]);
        else if (at == 2) { char *w = ad; for (int q = 0; q < 16; q++) { if (q == 4 || q == 6 || q == 8 || q == 10) *w++ = '-'; w += sprintf(w, "%02x", b[i + q]); } strcpy(w, ".local"); }
        else { char *w = ad; for (int q = 0; q < 16; q += 2) w += sprintf(w, "%s%x", q ? ":" : "", b[i + q] << 8 | b[i + q + 1]); }
        i += al; unsigned port = (unsigned)b[i] << 8 | b[i + 1]; i += 2;
        char *c2 = fmtS("%sa=candidate:%d 1 udp %u %s %u typ %s%s\r\n", sdp, k + 1, t ? 1686052607u : 2122260223u, ad, port, t ? "srflx raddr 0.0.0.0 rport 0" : "host", ""); free(sdp); sdp = c2;
    }
    char *c3 = fmtS("%sa=end-of-candidates\r\n", sdp); free(sdp); return c3;
}
/* 내 SDP 가 다 모이기를 기다림 (후보 모으기 · 3초 넘으면 모인 만큼) — 잠금을 풀고 기다림 */
static char *rtcLocal(int id, Env *env, Node *c, int *st) {
    double t0 = perf_now(); char buf[8192];
    for (;;) {
        int r = lm_rtc_local(id, buf, sizeof buf);
        if (r > 0) { buf[r < (int)sizeof buf ? r : (int)sizeof buf - 1] = 0; return strdup(buf); }
        if (r == -2 || perf_now() - t0 > 6000) return NULL;
        int k = sleepT(env, c); if (k != S_OK) { *st = k; return NULL; }
    }
}

/* ---- 짧은 코드 (공개 MQTT 중계 · 0.9.1 · 사용자가 고름) ----
 *   방장 lm.offer() → 코드 10자 (Crockford base32 · 50비트 · 「XXXX-XXXX-XX」) · 참가자 lm.answer("코드") → 답신 6자 (「XXX-XXX」 · 주제의 끝) → 방장 lm.accept · 한 코드로 여러 명
 *   공개 MQTT 중계 (wss · 여러 곳에 동시에) 로 WebRTC 연결 정보 (sdpPack) 만 주고받음 → 이어진 뒤 데이터는 바로 (P2P) · 중계에는 남지 않음
 *   주제 = "locmitt1/" + sha256("locmitt-topic:" + 코드) 앞 12바이트 · 방장 = 주제/h · 참가자 = 주제/g/<무작위>
 *   내용은 코드에서 만든 열쇠로 감춤 · 위조 막기 (sha256 흐름 암호 + HMAC-SHA256 16바이트) — 코드를 모르면 읽거나 끼어들 수 없음
 *   {"t":"o","g":참가자,"s":"LM…"} (참가자 → 방장 · 답이 올 때까지 3초마다) · {"t":"a","s":"LM…"} · {"t":"d","why":"game|full"} (방장 → 참가자)
 *   중계: JDH_LOCMITT_RELAY (쉼표로 · 시험) · 없으면 아래 공개 중계 셋 — 그 서버들이 멈추면 코드는 안 됨 (일련번호는 그대로) */
void jb_sha256(const void *m, size_t n, unsigned char out[32]); char *jb_rand_token(int n);
int jdh_ws_open_proto(const char *url, const char *proto);
static const char *RELAYS_DEF = "wss://broker.emqx.io:8084/mqtt,wss://broker.hivemq.com:8884/mqtt,wss://test.mosquitto.org:8081/mqtt";
static const char C32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
typedef struct { int ws, st; unsigned char *buf; int bn; long long t0, ping; } RL;   /* st: 0 여는 중 · 1 CONNECT 보냄 · 2 구독함 · 3 끊김 */
static RL RLS[4]; static int NRL;
static char TOPIC[64], SUBT[96]; static unsigned char KEY[32];
static char GID[24]; static int GRTC, GANS; static unsigned char *GOFFER; static int GOFN; static long long GSENT;   /* 참가자 */
typedef struct { char gid[24]; int rtc, ok; unsigned char *ans; int an; long long t0; } HP;   /* 방장: 중계로 들어오려는 참가자 (gid = 답신 코드 6자 · ok = 방장이 lm.accept 로 허락함) */
static HP HPS[16]; static int NHP;
static void randBytes(unsigned char *b, int n) {
    char *h = jb_rand_token(n * 2); for (int i = 0; i < n; i++) { unsigned v = 0; sscanf(h + i * 2, "%2x", &v); b[i] = (unsigned char)v; } free(h);
}
static void codeMake(char *out) { unsigned char r[10]; randBytes(r, 10); for (int i = 0; i < 10; i++) out[i] = C32[r[i] & 31]; out[10] = 0; }
static void codeShow(const char *c, char *o) { snprintf(o, 20, "%.4s-%.4s-%.2s", c, c + 4, c + 8); }
static int codeNorm(const char *in, char *out, int want) {   /* 소문자 · - · 빈칸 · O→0 · I/L→1 · U→V 를 받아 줌 */
    int n = 0;
    for (const char *p = in; *p; p++) {
        char ch = *p; if (ch == '-' || ch == ' ' || ch == '\t') continue;
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        if (ch == 'O') ch = '0'; if (ch == 'I' || ch == 'L') ch = '1'; if (ch == 'U') ch = 'V';
        if (!strchr(C32, ch) || n >= want) return 0; out[n++] = ch;
    }
    out[n] = 0; return n == want;
}
static void codeDerive(const char *code) {
    char b[64]; unsigned char h[32];
    snprintf(b, sizeof b, "locmitt-topic:%s", code); jb_sha256(b, strlen(b), h);
    int w = snprintf(TOPIC, sizeof TOPIC, "locmitt1/"); for (int i = 0; i < 12; i++) w += snprintf(TOPIC + w, sizeof TOPIC - w, "%02x", h[i]);
    snprintf(b, sizeof b, "locmitt-key:%s", code); jb_sha256(b, strlen(b), KEY);
}
static void hmac16(const unsigned char *m, int n, unsigned char out[16]) {
    unsigned char k[64], ih[32], *t = malloc((size_t)n + 64);
    memset(k, 0, 64); memcpy(k, KEY, 32);
    for (int i = 0; i < 64; i++) t[i] = k[i] ^ 0x36; memcpy(t + 64, m, (size_t)n); jb_sha256(t, (size_t)n + 64, ih);
    unsigned char o[96]; for (int i = 0; i < 64; i++) o[i] = k[i] ^ 0x5c; memcpy(o + 64, ih, 32); unsigned char f[32]; jb_sha256(o, 96, f);
    memcpy(out, f, 16); free(t);
}
static void xorStream(const unsigned char *nonce, unsigned char *d, int n) {
    unsigned char blk[48], ks[32]; memcpy(blk, KEY, 32); memcpy(blk + 32, nonce, 12);
    for (int i = 0; i < n; i += 32) { unsigned c = (unsigned)(i / 32); blk[44] = (unsigned char)(c >> 24); blk[45] = (unsigned char)(c >> 16); blk[46] = (unsigned char)(c >> 8); blk[47] = (unsigned char)c; jb_sha256(blk, 48, ks); for (int k = 0; k < 32 && i + k < n; k++) d[i + k] ^= ks[k]; }
}
static unsigned char *seal(const char *plain, int *outn) {   /* 12 nonce · 감춘 글자 · 16 HMAC */
    int n = (int)strlen(plain); unsigned char *o = malloc((size_t)n + 28);
    randBytes(o, 12); memcpy(o + 12, plain, (size_t)n); xorStream(o, o + 12, n); hmac16(o, n + 12, o + 12 + n);
    *outn = n + 28; return o;
}
static char *unseal(const unsigned char *b, int n) {
    if (n < 29 || n > 65536) return NULL;
    unsigned char t[16]; hmac16(b, n - 16, t); int bad = 0; for (int i = 0; i < 16; i++) bad |= t[i] ^ b[n - 16 + i]; if (bad) return NULL;
    char *o = malloc((size_t)n - 27); memcpy(o, b + 12, (size_t)n - 28); xorStream(b, (unsigned char *)o, n - 28); o[n - 28] = 0; return o;
}
/* MQTT 3.1.1 (QoS 0 만) — WebSocket 의 바이너리 틀 하나 = 패킷 (모아서 나눔) */
static void mqPacket(RL *r, int type, const unsigned char *body, int n) {
    unsigned char *f = malloc((size_t)n + 5); int k = 0; f[k++] = (unsigned char)type;
    int x = n; do { unsigned char d = x % 128; x /= 128; if (x) d |= 128; f[k++] = d; } while (x);
    memcpy(f + k, body, (size_t)n); jdh_ws_send(r->ws, f, k + n, 0); free(f);
}
static int putStr(unsigned char *b, const char *s) { int n = (int)strlen(s); b[0] = (unsigned char)(n >> 8); b[1] = (unsigned char)n; memcpy(b + 2, s, (size_t)n); return n + 2; }
static void mqConnect(RL *r) {
    unsigned char b[128]; int k = 0; k += putStr(b, "MQTT"); b[k++] = 4; b[k++] = 2; b[k++] = 0; b[k++] = 60;
    char cid[24]; char *h = jb_rand_token(16); snprintf(cid, sizeof cid, "lm%s", h); free(h); k += putStr(b + k, cid);
    mqPacket(r, 0x10, b, k);
}
static void mqSubscribe(RL *r, const char *topic) { unsigned char b[160]; int k = 0; b[k++] = 0; b[k++] = 1; k += putStr(b + k, topic); b[k++] = 0; mqPacket(r, 0x82, b, k); }
static void rlPublish(const char *topic, const unsigned char *d, int n) {
    unsigned char *b = malloc((size_t)n + 200); int k = putStr(b, topic); memcpy(b + k, d, (size_t)n);
    for (int i = 0; i < NRL; i++) if (RLS[i].st == 2) mqPacket(&RLS[i], 0x30, b, k + n);
    free(b);
}
static int rlReady(void) { for (int i = 0; i < NRL; i++) if (RLS[i].st == 2) return 1; return 0; }
static void rlDrop(void) { for (int i = 0; i < NRL; i++) { if (RLS[i].ws > 0) jdh_ws_close(RLS[i].ws); free(RLS[i].buf); } NRL = 0; }   /* 중계 연결만 닫음 */
static void rlOpenAll(void) {
    rlDrop();
    const char *e = getenv("JDH_LOCMITT_RELAY"); char *list = strdup(e && *e ? e : RELAYS_DEF), *save = NULL;
    for (char *u = strtok_r(list, ",", &save); u && NRL < 4; u = strtok_r(NULL, ",", &save)) {
        int ws = jdh_ws_open_proto(u, "mqtt"); if (ws <= 0) continue;
        memset(&RLS[NRL], 0, sizeof(RL)); RLS[NRL].ws = ws; RLS[NRL].t0 = peer_ms(); NRL++;
    }
    free(list);
}
static void rlCloseAll(void) {
    rlDrop();
    for (int i = 0; i < NHP; i++) { if (HPS[i].rtc > 0) lm_rtc_close(HPS[i].rtc); free(HPS[i].ans); } NHP = 0;
    free(GOFFER); GOFFER = NULL; GOFN = 0; GRTC = 0; GANS = 0; CODE[0] = 0; TOPIC[0] = 0; SUBT[0] = 0;
}
static void relayMsg(const char *topic, const unsigned char *pl, int pn);
static void rlPump(void) {
    long long now = peer_ms();
    for (int i = 0; i < NRL; i++) {
        RL *r = &RLS[i]; if (r->st == 3) continue;
        int s = jdh_ws_state(r->ws);
        if (s >= 2 || s < 0 || (r->st < 2 && now - r->t0 > 15000)) { jdh_ws_close(r->ws); r->ws = 0; r->st = 3; continue; }
        if (s == 1 && r->st == 0) { mqConnect(r); r->st = 1; r->ping = now; }
        for (int n; (n = jdh_ws_peek(r->ws)) >= 0; ) {
            if (r->bn + n > (32 << 20)) { jdh_ws_close(r->ws); r->ws = 0; r->st = 3; break; }   /* 중계가 끝나지 않는 메시지를 보냄 → 그 중계는 그만 씀 */
            r->buf = realloc(r->buf, (size_t)r->bn + (size_t)n + 1); jdh_ws_recv(r->ws, r->buf + r->bn, n); r->bn += n;
            for (;;) {   /* 다 온 패킷마다 */
                if (r->bn < 2) break;
                int len = 0, mul = 1, k = 1; unsigned char d;
                do { if (k >= r->bn) { len = -1; break; } d = r->buf[k++]; len += (d & 127) * mul; mul *= 128; } while ((d & 128) && k < 5);
                if (len < 0 || k + len > r->bn) break;
                int type = r->buf[0] >> 4; unsigned char *body = r->buf + k;
                if (type == 2 && r->st == 1) { r->st = 2; if (SUBT[0]) mqSubscribe(r, SUBT); }   /* CONNACK */
                else if (type == 3 && len >= 2) {   /* PUBLISH */
                    int tl = body[0] << 8 | body[1], q = (r->buf[0] >> 1) & 3, off = 2 + tl + (q ? 2 : 0);
                    if (off <= len) { char tp[128]; int cl = tl < 127 ? tl : 127; memcpy(tp, body + 2, (size_t)cl); tp[cl] = 0; relayMsg(tp, body + off, len - off); }
                }
                memmove(r->buf, r->buf + k + len, (size_t)(r->bn - k - len)); r->bn -= k + len;
            }
        }
        if (r->st == 2 && now - r->ping > 25000) { mqPacket(r, 0xC0, NULL, 0); r->ping = now; }
    }
}
static void relaySend(const char *topic, const char *json) { int n; unsigned char *b = seal(json, &n); rlPublish(topic, b, n); free(b); }
static void relayMsg(const char *topic, const unsigned char *pl, int pn) {
    char *m = unseal(pl, pn); if (!m) return;   /* 코드를 모르는 쪽이 보낸 것 · 깨진 것은 버림 */
    char *t = peer_jstr(m, "t");
    if (t && ROLE == 1 && !strcmp(t, "o")) {   /* 방장: 참가자의 연결 정보 → 답 */
        char *g = peer_jstr(m, "g"), *cs = peer_jstr(m, "s");
        if (g && cs && strlen(g) < 24) {
            int hi = -1; for (int i = 0; i < NHP; i++) if (!strcmp(HPS[i].gid, g)) hi = i;
            char gt[128]; snprintf(gt, sizeof gt, "%s/g/%s", TOPIC, g);
            if (hi >= 0) { if (HPS[hi].ans) rlPublish(gt, HPS[hi].ans, HPS[hi].an); }   /* 같은 것을 또 보냄 = 답을 못 받음 → 다시 */
            else {
                int kind, slot; uint32_t gm; unsigned pn2; char *sdp = sdpUnpack(cs, &kind, &slot, &gm, &pn2);
                const char *why = !sdp ? NULL : gm != (uint32_t)strtoul(GAME, NULL, 16) ? "game" : NMEM + NHP >= MAXP ? "full" : NULL;
                if (sdp && why) { char *d = fmtS("{\"t\":\"d\",\"why\":\"%s\"}", why); relaySend(gt, d); free(d); }
                else if (sdp && NHP < 16) {
                    int r = lm_rtc_new(0, LM_STUN);
                    if (r > 0 && lm_rtc_remote(r, sdp)) { memset(&HPS[NHP], 0, sizeof(HP)); snprintf(HPS[NHP].gid, 24, "%s", g); HPS[NHP].rtc = r; HPS[NHP].t0 = peer_ms(); NHP++;
                        char ks[24], kj[32]; snprintf(ks, sizeof ks, "%.3s-%.3s", g, g + 3); snprintf(kj, sizeof kj, "\"%s\"", ks); qpush("knock", 0, kj); }   /* 누가 들어오려 함 → receive 에 ["knock", 0, "답신 코드"] · lm.accept 로 허락 */
                    else if (r > 0) lm_rtc_close(r);
                }
                free(sdp);
            }
        }
        free(g); free(cs);
    } else if (t && ROLE == 2 && GRTC && !strcmp(t, "a") && !GANS) {   /* 참가자: 방장의 답 */
        char *cs = peer_jstr(m, "s"); int kind, slot; uint32_t gm; unsigned pn2; char *sdp = cs ? sdpUnpack(cs, &kind, &slot, &gm, &pn2) : NULL;
        if (sdp && lm_rtc_remote(GRTC, sdp)) { GANS = 1; PIN = pn2; }
        free(sdp); free(cs);
    } else if (t && ROLE == 2 && !strcmp(t, "d")) { char *w = peer_jstr(m, "why"); snprintf(DENY, sizeof DENY, "%s", w ? w : "?"); free(w); GST = 3; }
    free(t); free(m);
}
static void hpPump(void) {   /* 방장: 중계로 온 참가자의 답을 보내고 · 열리면 참가자 연결로 */
    if (!NRL && !NHP) return;
    rlPump();
    long long now = peer_ms();
    for (int i = 0; i < NHP; i++) {
        HP *h = &HPS[i];
        if (!h->ans && h->ok) {   /* 방장이 허락한 뒤에만 답함 */
            char buf[8192]; int r = lm_rtc_local(h->rtc, buf, sizeof buf);
            if (r > 0) { buf[r < (int)sizeof buf ? r : (int)sizeof buf - 1] = 0; char *code = sdpPack(buf, 2, 0);
                if (code) { char *j = fmtS("{\"t\":\"a\",\"s\":\"%s\"}", code); h->ans = seal(j, &h->an); free(j); free(code); char gt[128]; snprintf(gt, sizeof gt, "%s/g/%s", TOPIC, h->gid); rlPublish(gt, h->ans, h->an); } }
        }
        int s = lm_rtc_state(h->rtc);
        if (s == 1 && NG < LM_MAXP + 8) { G[NG].id = 0; G[NG].link = -h->rtc; G[NG].hello = 0; G[NG].t0 = now; NG++; free(h->ans); HPS[i--] = HPS[--NHP]; continue; }
        if (s >= 2 || s < 0 || now - h->t0 > (h->ok ? 60000 : 300000)) { lm_rtc_close(h->rtc); free(h->ans); HPS[i--] = HPS[--NHP]; }   /* 허락을 5분 · 이어지기를 1분 기다림 */
    }
}
static void gcPump(void) {   /* 참가자 (코드): 내 연결 정보를 방장 주제에 (답이 올 때까지 3초마다) · 이어지면 중계를 닫음 */
    if (!GRTC) return;
    if (GST >= 1) { rlDrop(); return; }
    rlPump();
    if (!GOFFER) {
        char buf[8192]; int r = lm_rtc_local(GRTC, buf, sizeof buf);
        if (r > 0) { buf[r < (int)sizeof buf ? r : (int)sizeof buf - 1] = 0; char *code = sdpPack(buf, 1, 0); if (code) { char *j = fmtS("{\"t\":\"o\",\"g\":\"%s\",\"s\":\"%s\"}", GID, code); GOFFER = seal(j, &GOFN); free(j); free(code); } }
    }
    long long now = peer_ms();
    if (GOFFER && !GANS && rlReady() && now - GSENT > 3000) { char ht[96]; snprintf(ht, sizeof ht, "%s/h", TOPIC); rlPublish(ht, GOFFER, GOFN); GSENT = now; }
}

int lm_stmt(Node *c, Env *env, int *st) {
    const char *n = c->name; *st = S_OK;
    /* 값은 잠그기 전에 셈 (셈 오류가 잠근 채로 나가지 않게) */
    int isSendTo = !strcmp(n, "sendTo");
    double d0 = (!strcmp(n, "host") || !strcmp(n, "kick") || isSendTo) ? evn(c->args.v[0], env) : 0;
    char *s0 = (!strcmp(n, "join") || !strcmp(n, "answer") || !strcmp(n, "accept")) ? evs(c->args.v[0], env) : NULL;
    char *jv = NULL; if (!strcmp(n, "send") || isSendTo) { Value v = ev(c->args.v[isSendTo ? 1 : 0], env); jv = json_of(v); v_free(&v); }
    pthread_mutex_lock(&LMU);
    pumpL();
    if (!strcmp(n, "host")) {   /* lm.host(최대 인원); — 일련번호 방 (EXE · APK) */
        if (ROLE) LRT(c, "이미 방에 있습니다 — 먼저 lm.leave(); 로 나가십시오");
        int mx = (int)d0;
        if (mx < 2 || mx > LM_MAXP) LRT(c->args.v[0], "최대 인원은 2 ~ %d 명입니다 (방장 포함 · 받은 값: %d)", LM_MAXP, mx);
        int s = 0, port = 0;   /* 먼저 엶 (Windows 는 소켓을 쓰기 전에 WSAStartup — net.c 가 함) */
        for (int p = LM_PORT; p < LM_PORT + 10 && s <= 0; p++) { s = lmListen(p); port = p; }
        if (s <= 0) {
#ifdef JB_WASM
            if (!getenv("JDH_LOCMITT_LOOPBACK")) LRT(c, "HTML (브라우저) 게임은 일련번호 방장이 될 수 없습니다 (브라우저는 포트를 열 수 없음) — lm.offer() as (\"코드\") 로 코드를 만들어 참가자에게 보내십시오 (EXE · APK 는 lm.host)");
#endif
            LRT(c, "방을 열지 못했습니다 (포트 %d ~ %d 을(를) 모두 쓰는 중이거나 막힘)", LM_PORT, LM_PORT + 9);
        }
        char ip[64] = ""; unsigned a = 0;
        { const char *lb = getenv("JDH_LOCMITT_LOOPBACK"); if (lb && *lb == '1') a = 0x7f000001u; }   /* 시험: 이 PC 안에서만 */
#ifdef JB_WASM
        if (!a && jbwl_lan(ip, sizeof ip) > 0) a = ipParse(ip);
#else
        { const char *fl = getenv("JDH_LOCMITT_LAN"); if (!a && fl && *fl) { snprintf(ip, sizeof ip, "%s", fl); a = ipParse(ip); } }   /* 시험: 같은 네트워크 주소를 정함 */
        if (!a) a = lanPrivate(ip, sizeof ip);
#endif
        char sb[40];
        if (!a || !serialMake(a, LM_PORT, 0, sb, sizeof sb)) { lmUnlisten(s); LRT(c, "같은 네트워크 (공유기 · 와이파이) 주소가 없습니다 (받은 주소: %s) — 와이파이 · 랜에 연결한 뒤 다시 하십시오", ip[0] ? ip : "없음"); }
        { const char *fp = getenv("JDH_LOCMITT_PIN"); PIN = fp && *fp ? (unsigned)atoi(fp) & 4095 : rnd12(); }   /* 시험: 늘 같은 일련번호 */
        serialMake(a, port, PIN, SERIAL, sizeof SERIAL);
        gameHash(); SRV = s; PORT = port; MAXP = mx; NEXTID = 1; ME = 1; NMEM = 0; memAdd(1); NG = 0; qclear(); ROLE = 1;
        startPump();
        NETSERIAL[0] = 0; UPNP_GEN++;
#ifndef JB_WASM
        if (a != 0x7f000001u && !getenv("JDH_LOCMITT_NOUPNP")) { UpArg *u = malloc(sizeof *u); u->port = port; u->gen = UPNP_GEN; snprintf(u->lan, sizeof u->lan, "%s", ip); pthread_t th; if (pthread_create(&th, NULL, upnpThread, u) == 0) pthread_detach(th); else free(u); }
#endif
        rt_sys("⇄ Locmitt 방을 열었습니다 — 일련번호 %s (%s:%d · 최대 %d명)", SERIAL, a == 0x7f000001u ? "127.0.0.1" : ip, port, mx);
        pthread_mutex_unlock(&LMU); return 1;
    }
    if (!strcmp(n, "join")) {   /* lm.join("일련번호"); — 들어갈 때까지 기다림 (8초) */
        rt_need_async(c);
        if (ROLE) LRT(c, "이미 방에 있습니다 — 먼저 lm.leave(); 로 나가십시오");
        char *sr = s0; unsigned ip = 0, pin = 0; int port = 0;
        if (!serialRead(sr, &ip, &port, &pin)) { char t[64]; snprintf(t, sizeof t, "%s", sr); free(sr); LRT(c->args.v[0], "일련번호가 아닙니다 (받은 값: \"%s\") — 방장의 lm.serial 을 그대로 넣으십시오", t); }
        char url[64]; snprintf(url, sizeof url, "ws://%u.%u.%u.%u:%d/", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, port);
        gameHash(); PIN = pin; snprintf(SERIAL, sizeof SERIAL, "%s", sr); free(sr);
        LINK = jdh_ws_open(url); GST = 0; HELLO = 0; DENY[0] = 0; ME = 0; NMEM = 0; qclear(); ROLE = 2;
        startPump();
        double t0 = perf_now();
        while (GST == 0 && perf_now() - t0 < 8000) { int r = sleepT(env, c); if (r != S_OK) { closeAll(); pthread_mutex_unlock(&LMU); *st = r; return 1; } }
        if (GST != 1) {
            char why[16]; snprintf(why, sizeof why, "%s", DENY); int g = GST; closeAll();
            if (g == 3 && !strcmp(why, "slow")) LRT(c, "틀린 일련번호를 너무 많이 넣어 방장이 잠시 막았습니다 — 1분쯤 뒤에 다시 하십시오");
            if (g == 3 && !strcmp(why, "pin")) LRT(c, "일련번호가 맞지 않습니다 — 방장의 lm.serial 을 다시 확인하십시오");
            if (g == 3 && !strcmp(why, "game")) LRT(c, "다른 게임의 방입니다 — 같은 게임끼리만 들어갈 수 있습니다");
            if (g == 3 && !strcmp(why, "full")) LRT(c, "방이 꽉 찼습니다");
            LRT(c, "방을 찾지 못했습니다 (%s) — 일련번호가 맞는지 · 방장이 방을 열어 두었는지 확인하십시오 (보통 일련번호는 같은 와이파이 · 공유기에서만 · 인터넷은 방장의 lm.netSerial 이나 짧은 코드 · https 로 연 웹 페이지에서는 일련번호로 들어갈 수 없음)", url);
        }
        rt_sys("⇄ Locmitt 방에 들어갔습니다 — 내 번호 %d (%d명)", ME, NMEM);
        pthread_mutex_unlock(&LMU); return 1;
    }
    if (!strcmp(n, "send") || isSendTo) {   /* lm.send(값); · lm.sendTo(번호, 값); — 끊긴 뒤에는 아무것도 하지 않음 (receive 가 "end" 를 줌) */
        int to = isSendTo ? (int)d0 : 0;
        if (!ROLE && WASIN) { free(jv); pthread_mutex_unlock(&LMU); return 1; }   /* 방에서 나온 뒤 (lm.on 을 본 바로 뒤에 다른 run 이 "end" 를 받거나 나갈 수 있음) */
        if (!ROLE) LRT(c, "방에 들어가 있지 않습니다 — lm.host · lm.join · lm.offer · lm.answer 로 먼저 들어가십시오");
        if (ROLE == 1) { char *o = fmtS("{\"t\":\"msg\",\"from\":%d,\"v\":%s}", ME, jv); for (int k = 0; k < NG; k++) if (G[k].hello == 1 && (!to || G[k].id == to)) lkSend(G[k].link, o); free(o); }
        else if (ROLE == 2 && GST == 1 && to != ME) {
            char *d = fmtS("{\"t\":\"msg\",\"v\":%s}", jv), sk[LM_MAXP * 6 + 4]; int w = 0; sk[0] = 0;
            for (int i = 0; i < ND; i++) if ((!to || D[i].id == to) && dlOpen(D[i].id) && lkSend(-D[i].rtc, d)) w += snprintf(sk + w, sizeof sk - w, "%s%d", w ? "," : "", D[i].id);   /* 참가자끼리 바로 */
            free(d);
            if (!(to && w)) { char *o = fmtS("{\"t\":\"msg\",\"to\":%d,\"skip\":[%s],\"v\":%s}", to, sk, jv); lkSend(LINK, o); free(o); }   /* 나머지는 방장을 거쳐 */
        }
        free(jv); pthread_mutex_unlock(&LMU); return 1;
    }
    if (!strcmp(n, "receive")) {   /* lm.receive() as ("m"); — 올 때까지 기다림 · m = [종류, 보낸 번호, 값] */
        rt_need_async(c); int in = ROLE;
        for (;;) {
            if (NQ) break;
            if (!ROLE && in) {   /* 기다리는 동안 이 쪽에서 lm.leave() — 방이 닫힌 것과 같이 "end" (오류로 받는 run 이 죽으면 다음 방에서 아무것도 못 받음) */
                pthread_mutex_unlock(&LMU);
                Value l = v_list(1); list_push(l.u.l, v_str("end")); list_push(l.u.l, v_num(0)); list_push(l.u.l, v_num(0));
                Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = l; return 1;
            }
            if (ROLE) in = ROLE;
            if (!ROLE) LRT(c, "방에 들어가 있지 않습니다 — lm.host · lm.join 으로 먼저 들어가십시오");
            if (ROLE == 2 && GST >= 2) LRT(c, "방이 닫혔습니다 (\"end\" 를 받은 뒤) — 다시 lm.join 하십시오");
            int r = sleepT(env, c); if (r != S_OK) { pthread_mutex_unlock(&LMU); *st = r; return 1; }
            pumpL();
        }
        LQ e = Q[0]; QB -= (long long)strlen(e.json); memmove(Q, Q + 1, sizeof(LQ) * (NQ - 1)); NQ--;
        if (ROLE == 2 && GST >= 2 && !NQ) closeAll();   /* "end" 를 꺼냈으면 방에서 나온 것 */
        pthread_mutex_unlock(&LMU);
        Value v; if (peer_jparse(e.json, &v) <= 0) v = v_str(e.json);
        Value l = v_list(1); list_push(l.u.l, v_str(e.kind)); list_push(l.u.l, v_num(e.from)); list_push(l.u.l, v);
        free(e.kind); free(e.json);
        Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = l; return 1;
    }
    if (!strcmp(n, "leave")) { closeAll(); pthread_mutex_unlock(&LMU); return 1; }
    if (!strcmp(n, "kick")) {   /* lm.kick(번호); — 방장만 · 없는 번호는 무시 */
        int id = (int)d0;
        if (ROLE != 1) LRT(c, "lm.kick 은 방장만 씁니다");
        for (int k = 0; k < NG; k++) if (G[k].hello == 1 && G[k].id == id) { lkClose(G[k].link); }
        pumpL(); pthread_mutex_unlock(&LMU); return 1;
    }
    if (!strcmp(n, "offer")) {   /* lm.offer() as ("코드"); — 방장: 짧은 코드 방 (공개 중계 · 인터넷 · 셋 다) · 일련번호 방에도 더할 수 있음 · 다시 부르면 같은 코드 */
        rt_need_async(c);
        if (ROLE == 2) LRT(c, "참가자는 방 코드를 만들 수 없습니다 — 코드는 방장이 lm.offer 로 만들고, 참가자는 lm.answer(\"코드\") 로 들어갑니다");
        int fresh = !ROLE;
        if (!ROLE) {
            gameHash(); { const char *fp = getenv("JDH_LOCMITT_PIN"); PIN = fp && *fp ? (unsigned)atoi(fp) & 4095 : rnd12(); }
            SRV = 0; SERIAL[0] = 0; MAXP = LM_MAXP; NEXTID = 1; ME = 1; NMEM = 0; memAdd(1); NG = 0; qclear(); ROLE = 1; startPump();
        }
        if (!CODE[0]) {
            codeMake(CODE); codeDerive(CODE); rlOpenAll(); snprintf(SUBT, sizeof SUBT, "%s/h", TOPIC);
            double t0 = perf_now();
            while (!rlReady() && perf_now() - t0 < 12000) { int r = sleepT(env, c); if (r != S_OK) { *st = r; pthread_mutex_unlock(&LMU); return 1; } }
            if (!rlReady()) { rlCloseAll(); CODE[0] = 0; if (fresh) closeAll(); LRT(c, "중계 (공개 서버) 에 연결하지 못했습니다 — 인터넷 연결을 확인하십시오 (같은 와이파이라면 lm.host 의 일련번호는 중계 없이 됨)"); }
        }
        char shown[20]; codeShow(CODE, shown);
        pthread_mutex_unlock(&LMU);
        Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = v_str(shown); return 1;
    }
    if (!strcmp(n, "answer")) {   /* lm.answer("코드") as ("답신"); — 참가자: 방장의 코드로 들어가기를 청함 → 답신 코드 (6자) 를 방장에게 · 방장이 lm.accept 하면 이어짐 (lm.on · receive) */
        rt_need_async(c);
        if (ROLE) LRT(c, "이미 방에 있습니다 — 먼저 lm.leave(); 로 나가십시오");
        char cd[16]; int ok = codeNorm(s0, cd, 10); char got[64]; snprintf(got, sizeof got, "%s", s0); free(s0);
        if (!ok) LRT(c->args.v[0], "방 코드가 아닙니다 (받은 값: \"%s\") — 방장의 코드 (예: K7QM-2XAP-9F · 10자) 를 그대로 넣으십시오", got);
        int id = lm_rtc_new(1, LM_STUN);
        if (id <= 0) LRT(c, "이 판에서는 코드 (WebRTC) 를 쓸 수 없습니다");
        gameHash(); codeDerive(cd); { unsigned char rb[6]; randBytes(rb, 6); for (int q = 0; q < 6; q++) GID[q] = C32[rb[q] & 31]; GID[6] = 0; }   /* 답신 코드 6자 */
        snprintf(SUBT, sizeof SUBT, "%s/g/%s", TOPIC, GID);
        GRTC = id; GANS = 0; free(GOFFER); GOFFER = NULL; GSENT = 0;
        SERIAL[0] = 0; LINK = -id; GST = 0; HELLO = 0; DENY[0] = 0; ME = 0; NMEM = 0; qclear(); ROLE = 2;
        rlOpenAll(); startPump();
        double t0 = perf_now();
        while (!GSENT && GST == 0 && perf_now() - t0 < 12000) { int r = sleepT(env, c); if (r != S_OK) { closeAll(); pthread_mutex_unlock(&LMU); *st = r; return 1; } }
        if (!GSENT || GST == 3) {
            char why[16]; snprintf(why, sizeof why, "%s", DENY); int g = GST; closeAll();
            if (g == 3 && !strcmp(why, "game")) LRT(c, "다른 게임의 방입니다 — 같은 게임끼리만 들어갈 수 있습니다");
            if (g == 3 && !strcmp(why, "full")) LRT(c, "방이 꽉 찼습니다");
            LRT(c, "중계 (공개 서버) 에 연결하지 못했습니다 — 인터넷 연결을 확인하십시오");
        }
        char rc[12]; snprintf(rc, sizeof rc, "%.3s-%.3s", GID, GID + 3);
        rt_sys("⇄ Locmitt 들어가기를 청했습니다 — 답신 코드 %s 를 방장에게", rc);
        pthread_mutex_unlock(&LMU);
        Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = v_str(rc); return 1;
    }
    if (!strcmp(n, "accept")) {   /* lm.accept("답신 코드"); — 방장: 그 참가자를 들임 (청함이 아직 안 왔으면 10초 기다림) · 열리면 receive 에 "join" */
        rt_need_async(c);
        if (ROLE != 1 || !CODE[0]) LRT(c, "lm.accept 는 lm.offer 로 코드 방을 연 방장이 씁니다");
        char rc[12]; int ok = codeNorm(s0, rc, 6); char got[64]; snprintf(got, sizeof got, "%s", s0); free(s0);
        if (!ok) LRT(c->args.v[0], "답신 코드가 아닙니다 (받은 값: \"%s\") — 참가자의 답신 코드 (예: 7KQ-2MX · 6자) 를 그대로 넣으십시오", got);
        double t0 = perf_now(); int hit = 0;
        for (;;) {
            for (int q = 0; q < NHP; q++) if (!strcmp(HPS[q].gid, rc)) { HPS[q].ok = 1; HPS[q].t0 = peer_ms(); hit = 1; }
            if (hit || perf_now() - t0 > 10000) break;
            int r = sleepT(env, c); if (r != S_OK) { pthread_mutex_unlock(&LMU); *st = r; return 1; }
        }
        if (!hit) LRT(c->args.v[0], "이 답신 코드로 들어오려는 사람이 없습니다 (%s) — 참가자가 lm.answer 로 코드를 넣었는지 확인하십시오", got);
        pthread_mutex_unlock(&LMU); return 1;
    }
    free(s0); free(jv); pthread_mutex_unlock(&LMU); return 0;
}
/* 식: lm.on · isHost · me · count · msgs · serial · peers · direct (key 0 ~ 7) */
static const char *const LM_VALS[] = { "on", "isHost", "me", "count", "msgs", "serial", "peers", "direct", "code", "netSerial" };
int lm_value_key(const char *name) { for (int i = 0; i < 10; i++) if (!strcmp(name, LM_VALS[i])) return i; return -1; }
Value lm_value(int k) {
    pthread_mutex_lock(&LMU); pumpL(); Value r;
    switch (k) {
    case 0: r = v_num(ROLE == 1 || (ROLE == 2 && GST == 1)); break;
    case 1: r = v_num(ROLE == 1); break;
    case 2: r = v_num(ROLE ? ME : 0); break;
    case 3: r = v_num(ROLE ? NMEM : 0); break;
    case 4: r = v_num(NQ); break;
    case 5: r = v_str(ROLE == 1 ? SERIAL : ""); break;
    case 9: r = v_str(ROLE == 1 ? NETSERIAL : ""); break;   /* 인터넷용 일련번호 (UPnP) */
    case 8: { char sh[20] = ""; if (ROLE == 1 && CODE[0]) codeShow(CODE, sh); r = v_str(sh); break; }   /* 방장의 짧은 코드 */
    case 7: { int n = 0; if (ROLE == 2) for (int i = 0; i < ND; i++) if (dlOpen(D[i].id)) n++; r = v_num(n); break; }   /* 참가자끼리 바로 이어진 수 */
    default: { int ids[LM_MAXP + 1], n = ROLE ? NMEM : 0; memcpy(ids, MEM, sizeof(int) * n); pthread_mutex_unlock(&LMU);
        Value l = v_list(1); for (int i = 0; i < n; i++) list_push(l.u.l, v_num(ids[i])); return l; }
    }
    pthread_mutex_unlock(&LMU); return r;
}
#ifdef JB_WASM
/* 브라우저의 RTCPeerConnection (jbw.mjs 의 jbwr) */
__attribute__((import_module("jbwr"), import_name("new"))) int jbwr_new(int offerer, const char *stun);
__attribute__((import_module("jbwr"), import_name("remote"))) int jbwr_remote(int id, const char *sdp);
__attribute__((import_module("jbwr"), import_name("local"))) int jbwr_local(int id, char *out, int n);
__attribute__((import_module("jbwr"), import_name("state"))) int jbwr_state(int id);
__attribute__((import_module("jbwr"), import_name("send"))) int jbwr_send(int id, const char *s, int n);
__attribute__((import_module("jbwr"), import_name("peek"))) int jbwr_peek(int id);
__attribute__((import_module("jbwr"), import_name("recv"))) int jbwr_recv(int id, char *buf, int n);
__attribute__((import_module("jbwr"), import_name("close"))) void jbwr_close(int id);
int lm_rtc_new(int offerer, const char *stun) { return jbwr_new(offerer, stun); }
int lm_rtc_remote(int id, const char *sdp) { return jbwr_remote(id, sdp); }
int lm_rtc_local(int id, char *out, int n) { return jbwr_local(id, out, n); }
int lm_rtc_state(int id) { return jbwr_state(id); }
int lm_rtc_send(int id, const char *s, int n) { return jbwr_send(id, s, n); }
int lm_rtc_peek(int id) { return jbwr_peek(id); }
int lm_rtc_recv(int id, char *buf, int n) { return jbwr_recv(id, buf, n); }
void lm_rtc_close(int id) { jbwr_close(id); }
#endif
