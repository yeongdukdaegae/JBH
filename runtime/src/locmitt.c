/* Locmitt — 같은 게임을 가진 사람끼리 주고받기 (0.10.0 · EXE · HTML · APK · 서버 없음 · Use Locmitt call lm;)
 *   ① 일련번호 (같은 네트워크): 방장 lm.host(최대 인원);  (EXE · APK — 브라우저 (HTML) 는 포트를 열 수 없음) → 식 lm.serial
 *      참가자 lm.join("일련번호");  (모두) — 일련번호 = 방장의 같은 네트워크 주소 · 포트 · 방 PIN (네트워크에 알리는 방송 없이 HTML 도 참가)
 *   ③ 코드 교환 (WebRTC · P2P · 셋 다 방장 · 참가): 방장 lm.offer() as ("코드") → 참가자 lm.answer("코드") as ("답 코드") → 방장 lm.accept("답 코드");
 *   주고받기: lm.send(값); (모두에게) · lm.sendTo(번호, 값); · lm.receive() as ("m"); → m = [종류, 보낸 번호, 값] — "join" · "leave" · "msg" · "end" (방이 닫힘)
 *      lm.leave(); (나감 · 방장이면 방을 닫음) · lm.kick(번호); (방장)
 *   식: lm.on (방에 있음) · lm.isHost · lm.me (내 번호 · 방장 = 1) · lm.count (방의 사람 수) · lm.msgs (쌓인 것) · lm.serial · lm.peers ([번호, …])
 *   규약 (WebSocket · DataChannel 의 글자 메시지 하나 = JSON 하나):
 *      참가자 → 방장 {"t":"hello","v":1,"pin":N,"game":"…"} → {"t":"welcome","me":n,"max":m,"peers":[…]} 또는 {"t":"deny","why":"pin|game|full"}
 *      {"t":"join","p":n} · {"t":"left","p":n} (방장 → 모두) · 참가자 → 방장 {"t":"msg","to":0|n,"v":값} → 방장이 {"t":"msg","from":n,"v":값} 로 전함
 *   방장이 모두 이어 줌 (별 모양) — 참가자끼리도 방장을 거쳐 전해짐
 *   EXE: 받기 · 전하기는 따로 도는 스레드가 함 (JB 코드가 lm 을 부르지 않아도 방장이 계속 전함) · 그 스레드는 글자만 다룸 (값은 receive 에서 만듦)
 *   wasm (HTML · APK): 스레드가 없어 lm 명령 · 식과 차례 넘김 (jbw_next → lm_tick) 마다 */
#ifdef _WIN32
#define _CRT_RAND_S
#endif
#include "rt.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <pthread.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif
int jdh_ws_open(const char *url); int jdh_ws_state(int id); int jdh_ws_send(int id, const void *data, int n, int text);
int jdh_ws_peek(int id); int jdh_ws_recv(int id, void *buf, int n); void jdh_ws_close(int id);
int jdh_srv_listen(int port, int flags); int jdh_srv_ws(int sid); int jdh_srv_next(int sid); void jdh_srv_close(int sid);
int jdh_req_respond(int rid, int status, const char *headers, const void *body, int n);
char *peer_jfield(const char *s, const char *key); char *peer_jstr(const char *s, const char *key); int peer_jparse(const char *s, Value *v);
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
static LQ *Q; static int NQ;
static int THR;

/* ---- 연결 (지금은 WebSocket — 코드 교환은 같은 번호 자리에 DataChannel) ---- */
static int lkSend(int l, const char *s) { return l ? jdh_ws_send(l, s, (int)strlen(s), 1) : 0; }
static int lkState(int l) { return l ? jdh_ws_state(l) : 2; }
static char *lkRecv(int l) { if (!l) return NULL; int n = jdh_ws_peek(l); if (n < 0) return NULL; char *b = malloc((size_t)n + 1); int got = jdh_ws_recv(l, b, n); b[got > 0 ? got : 0] = 0; return b; }
static void lkClose(int l) { if (l) jdh_ws_close(l); }
static int lmListen(int port) {
#ifdef JB_WASM
    return jbwl_listen(port);
#else
    return jdh_srv_listen(port, 0);   /* 모든 주소 (같은 네트워크의 휴대폰 등 · 처음이면 방화벽이 물을 수 있음) */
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
    if (NQ >= 10000) { free(Q[0].kind); free(Q[0].json); memmove(Q, Q + 1, sizeof(LQ) * (NQ - 1)); NQ--; }   /* 아무도 꺼내지 않으면 오래된 것부터 버림 */
    Q = realloc(Q, sizeof(LQ) * (NQ + 1)); Q[NQ].kind = strdup(kind); Q[NQ].from = from; Q[NQ].json = strdup(json ? json : "0"); NQ++;
}
static void qclear(void) { for (int i = 0; i < NQ; i++) { free(Q[i].kind); free(Q[i].json); } NQ = 0; }
static void memAdd(int id) { for (int i = 0; i < NMEM; i++) if (MEM[i] == id) return; if (NMEM < LM_MAXP) MEM[NMEM++] = id; }
static void memDel(int id) { for (int i = 0; i < NMEM; i++) if (MEM[i] == id) { memmove(MEM + i, MEM + i + 1, sizeof(int) * (NMEM - i - 1)); NMEM--; return; } }
static char *fmtS(const char *f, ...) { va_list a; va_start(a, f); int n = vsnprintf(NULL, 0, f, a); va_end(a); char *o = malloc((size_t)n + 1); va_start(a, f); vsnprintf(o, (size_t)n + 1, f, a); va_end(a); return o; }

/* ---- 방장 ---- */
static void hostBcast(const char *m, int except) { for (int k = 0; k < NG; k++) if (G[k].hello == 1 && G[k].id != except) lkSend(G[k].link, m); }
static void hostMsg(LG *g, const char *m) {
    char *t = peer_jstr(m, "t"); if (!t) return;
    if (g->hello == 0 && !strcmp(t, "hello")) {
        char *pin = peer_jfield(m, "pin"), *game = peer_jstr(m, "game");
        const char *why = !pin || (unsigned)strtoul(pin, NULL, 10) != PIN ? "pin" : !game || strcmp(game, GAME) ? "game" : NMEM >= MAXP ? "full" : NULL;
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
        char *to = peer_jfield(m, "to"), *v = peer_jfield(m, "v"); int tn = to ? atoi(to) : 0;
        if (v) {
            if (tn == 0 || tn == ME) qpush("msg", g->id, v);
            if (tn != ME) { char *o = fmtS("{\"t\":\"msg\",\"from\":%d,\"v\":%s}", g->id, v); for (int k = 0; k < NG; k++) if (G[k].hello == 1 && G[k].id != g->id && (tn == 0 || G[k].id == tn)) lkSend(G[k].link, o); free(o); }
        }
        free(to); free(v);
    } else if (!strcmp(t, "ping")) { char *v = peer_jfield(m, "v"); char *o = fmtS("{\"t\":\"pong\",\"v\":%s}", v ? v : "0"); lkSend(g->link, o); free(o); free(v); }
    free(t);
}
static void hostPump(void) {
    long long now = peer_ms();
    for (int w; SRV > 0 && (w = lmAccept(SRV)); ) { if (NG >= LM_MAXP + 8) { lkClose(w); continue; } G[NG].id = 0; G[NG].link = w; G[NG].hello = 0; G[NG].t0 = now; NG++; }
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
        if (t[0] == 'j') { memAdd(id); qpush("join", id, "0"); } else { memDel(id); qpush("leave", id, "0"); }
    } else if (!strcmp(t, "msg")) {
        char *f = peer_jfield(m, "from"), *v = peer_jfield(m, "v");
        if (v) qpush("msg", f ? atoi(f) : 0, v);
        free(f); free(v);
    }
    free(t);
}
static void guestPump(void) {
    if (GST >= 2) return;
    int s = lkState(LINK);
    if (s == 1 && !HELLO) { char *h = fmtS("{\"t\":\"hello\",\"v\":1,\"pin\":%u,\"game\":\"%s\"}", PIN, GAME); lkSend(LINK, h); free(h); HELLO = 1; }
    for (char *m; GST < 2 && (m = lkRecv(LINK)); free(m)) guestMsg(m);
    if (GST < 2 && (s >= 2 || s < 0)) { if (GST == 1) qpush("end", 0, "0"); GST = 2; NMEM = 0; }
    if (GST >= 2) { lkClose(LINK); LINK = 0; }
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
static void closeAll(void) {
    if (ROLE == 1) { for (int k = 0; k < NG; k++) lkClose(G[k].link); NG = 0; if (SRV > 0) lmUnlisten(SRV); SRV = 0; }
    if (ROLE == 2) { lkClose(LINK); LINK = 0; }
    ROLE = 0; ME = 0; NMEM = 0; SERIAL[0] = 0; GST = 0; HELLO = 0; DENY[0] = 0; qclear();
}
void lm_close_all(void) { pthread_mutex_lock(&LMU); closeAll(); pthread_mutex_unlock(&LMU); }

/* ---- 일련번호: 방장의 같은 네트워크 주소 (사설 IPv4) · 포트 · 방 PIN 을 수 하나로 ----
 *   끝 2비트 = 주소 종류 (0 = 192.168.c.d · 1 = 172.16~31.x.y · 2 = 10.x.y.z · 3 = 127.0.0.1 (이 PC · 시험)) · 다음 12비트 = PIN
 *   다음 1비트 = 기본 포트 (7350) 가 아님 → 4비트 (7350 + 0 ~ 15) · 나머지 = 주소 (16 · 20 · 24비트) → 192.168 = 10자리 이하 · 172.16 = 11 · 10.x = 12 */
static int serialMake(unsigned ip, int port, unsigned pin, char *out, int n) {
    unsigned a = ip >> 24, b = (ip >> 16) & 255, c = (ip >> 8) & 255, d = ip & 255; uint64_t N; int type;
    if (ip == 0x7f000001u) { type = 3; N = 0; }
    else if (a == 192 && b == 168) { type = 0; N = (c << 8) | d; }
    else if (a == 172 && (b & 0xf0) == 16) { type = 1; N = ((uint64_t)(b & 15) << 16) | (c << 8) | d; }
    else if (a == 10) { type = 2; N = ((uint64_t)b << 16) | (c << 8) | d; }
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
    if (type == 3) { if (N) return 0; *ip = 0x7f000001u; }
    else if (type == 0) { if (N >> 16) return 0; *ip = (192u << 24) | (168u << 16) | (unsigned)N; }
    else if (type == 1) { if (N >> 20) return 0; *ip = (172u << 24) | ((16u | (unsigned)(N >> 16)) << 16) | (unsigned)(N & 0xffff); }
    else { if (N >> 24) return 0; *ip = (10u << 24) | (unsigned)N; }
    return 1;
}
static unsigned ipParse(const char *s) { unsigned a, b, c, d; if (sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return 0; return (a << 24) | (b << 16) | (c << 8) | d; }
static void gameHash(void) {   /* 같은 게임인지 — 프로젝트 이름의 FNV-1a */
    uint32_t h = 2166136261u; for (const char *p = P.name ? P.name : ""; *p; p++) { h ^= (unsigned char)*p; h *= 16777619u; }
    snprintf(GAME, sizeof GAME, "%08x", h);
}
static unsigned rnd12(void) {
    unsigned r = (unsigned)time(NULL) ^ (unsigned)(peer_ms() * 2654435761u) ^ (unsigned)(uintptr_t)&r;
#ifdef _WIN32
    unsigned x; if (rand_s(&x) == 0) r ^= x;
#endif
    r ^= r >> 13; r *= 0x5bd1e995u; r ^= r >> 15; return r & 4095;
}

/* ---- 명령 ---- */
#define LRT(n, ...) do { pthread_mutex_unlock(&LMU); RT(n, __VA_ARGS__); } while (0)
static int sleepT(Env *env, Node *c) { extern int rt_peer_sleep(double ms, Env *env, Node *c); pthread_mutex_unlock(&LMU); int r = rt_peer_sleep(8, env, c); pthread_mutex_lock(&LMU); return r; }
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
        char ip[64] = ""; unsigned a = 0;
        { const char *lb = getenv("JDH_LOCMITT_LOOPBACK"); if (lb && *lb == '1') a = 0x7f000001u; }   /* 시험: 이 PC 안에서만 */
#ifdef JB_WASM
        if (!a) { if (jbwl_lan(ip, sizeof ip) > 0) a = ipParse(ip); else LRT(c, "HTML (브라우저) 게임은 일련번호 방장이 될 수 없습니다 (브라우저는 포트를 열 수 없음) — lm.offer() as (\"코드\") 로 코드를 만들어 참가자에게 보내십시오 (EXE · APK 는 lm.host)"); }
#else
        if (!a) { peer_lan_addr(ip, sizeof ip); a = ipParse(ip); }
#endif
        char sb[40];
        if (!a || !serialMake(a, LM_PORT, 0, sb, sizeof sb)) LRT(c, "같은 네트워크 (공유기 · 와이파이) 주소가 없습니다 (받은 주소: %s) — 와이파이 · 랜에 연결한 뒤 다시 하십시오", ip[0] ? ip : "없음");
        int s = 0, port = 0;
        for (int p = LM_PORT; p < LM_PORT + 10 && s <= 0; p++) { s = lmListen(p); port = p; }
        if (s <= 0) LRT(c, "방을 열지 못했습니다 (포트 %d ~ %d 을(를) 모두 쓰는 중이거나 막힘)", LM_PORT, LM_PORT + 9);
        { const char *fp = getenv("JDH_LOCMITT_PIN"); PIN = fp && *fp ? (unsigned)atoi(fp) & 4095 : rnd12(); }   /* 시험: 늘 같은 일련번호 */
        serialMake(a, port, PIN, SERIAL, sizeof SERIAL);
        gameHash(); SRV = s; PORT = port; MAXP = mx; NEXTID = 1; ME = 1; NMEM = 0; memAdd(1); NG = 0; qclear(); ROLE = 1;
        startPump();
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
            if (g == 3 && !strcmp(why, "pin")) LRT(c, "일련번호가 맞지 않습니다 — 방장의 lm.serial 을 다시 확인하십시오");
            if (g == 3 && !strcmp(why, "game")) LRT(c, "다른 게임의 방입니다 — 같은 게임끼리만 들어갈 수 있습니다");
            if (g == 3 && !strcmp(why, "full")) LRT(c, "방이 꽉 찼습니다");
            LRT(c, "방을 찾지 못했습니다 (%s) — 같은 네트워크 (공유기 · 와이파이) 인지 · 일련번호가 맞는지 확인하십시오 (https 로 연 웹 페이지에서는 일련번호로 들어갈 수 없음 — 코드 교환을 쓰십시오)", url);
        }
        rt_sys("⇄ Locmitt 방에 들어갔습니다 — 내 번호 %d (%d명)", ME, NMEM);
        pthread_mutex_unlock(&LMU); return 1;
    }
    if (!strcmp(n, "send") || isSendTo) {   /* lm.send(값); · lm.sendTo(번호, 값); — 끊긴 뒤에는 아무것도 하지 않음 (receive 가 "end" 를 줌) */
        int to = isSendTo ? (int)d0 : 0;
        if (!ROLE) LRT(c, "방에 들어가 있지 않습니다 — lm.host · lm.join · lm.offer · lm.answer 로 먼저 들어가십시오");
        if (ROLE == 1) { char *o = fmtS("{\"t\":\"msg\",\"from\":%d,\"v\":%s}", ME, jv); for (int k = 0; k < NG; k++) if (G[k].hello == 1 && (!to || G[k].id == to)) lkSend(G[k].link, o); free(o); }
        else if (ROLE == 2 && GST == 1 && to != ME) { char *o = fmtS("{\"t\":\"msg\",\"to\":%d,\"v\":%s}", to, jv); lkSend(LINK, o); free(o); }
        free(jv); pthread_mutex_unlock(&LMU); return 1;
    }
    if (!strcmp(n, "receive")) {   /* lm.receive() as ("m"); — 올 때까지 기다림 · m = [종류, 보낸 번호, 값] */
        rt_need_async(c);
        for (;;) {
            if (NQ) break;
            if (!ROLE) LRT(c, "방에 들어가 있지 않습니다 — lm.host · lm.join 으로 먼저 들어가십시오");
            if (ROLE == 2 && GST >= 2) LRT(c, "방이 닫혔습니다 (\"end\" 를 받은 뒤) — 다시 lm.join 하십시오");
            int r = sleepT(env, c); if (r != S_OK) { pthread_mutex_unlock(&LMU); *st = r; return 1; }
            pumpL();
        }
        LQ e = Q[0]; memmove(Q, Q + 1, sizeof(LQ) * (NQ - 1)); NQ--;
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
    if (!strcmp(n, "offer") || !strcmp(n, "answer") || !strcmp(n, "accept")) LRT(c, "lm.%s (코드 교환) 은 아직 만드는 중입니다", n);
    free(s0); free(jv); pthread_mutex_unlock(&LMU); return 0;
}
/* 식: lm.on · isHost · me · count · msgs · serial · peers (key 0 ~ 6) */
static const char *const LM_VALS[] = { "on", "isHost", "me", "count", "msgs", "serial", "peers" };
int lm_value_key(const char *name) { for (int i = 0; i < 7; i++) if (!strcmp(name, LM_VALS[i])) return i; return -1; }
Value lm_value(int k) {
    pthread_mutex_lock(&LMU); pumpL(); Value r;
    switch (k) {
    case 0: r = v_num(ROLE == 1 || (ROLE == 2 && GST == 1)); break;
    case 1: r = v_num(ROLE == 1); break;
    case 2: r = v_num(ROLE ? ME : 0); break;
    case 3: r = v_num(ROLE ? NMEM : 0); break;
    case 4: r = v_num(NQ); break;
    case 5: r = v_str(ROLE == 1 ? SERIAL : ""); break;
    default: { int ids[LM_MAXP + 1], n = ROLE ? NMEM : 0; memcpy(ids, MEM, sizeof(int) * n); pthread_mutex_unlock(&LMU);
        Value l = v_list(1); for (int i = 0; i < n; i++) list_push(l.u.l, v_num(ids[i])); return l; }
    }
    pthread_mutex_unlock(&LMU); return r;
}
