/* 밖의 프로그램 (백엔드) 과 주고받기 — 엔진 1.8 · 에디터 (웹) 의 peers 와 같은 뜻 · sdk/bridge 의 도우미와 같은 규약
 *   zer.connect("p", "ws://…")  · zer.spawn("p", "명령", ["인자", …]) (표준 입출력 · 한 줄 = 메시지 하나)
 *   zer.emit("p", "알림", 값) · zer.ask("p", "함수", [인자…]) as ("변수") (10초) · zer.receive("p") as ("compound 변수") · zer.disconnect("p")
 *   식: zer.peerOn("p") (연결됨 1) · zer.peerMsgs("p") (쌓인 알림 수)
 *   규약: {"t":"call","id":n,"fn":"…","args":[…]} → {"t":"ret","id":n,"v":…} · {"t":"err","id":n,"msg":"…"} · {"t":"ev","name":"…","v":…} */
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <math.h>
#include <stdint.h>
#include <time.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#else
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#ifndef JB_WASM
#include <signal.h>
#include <sys/wait.h>
#endif
#endif
int jdh_ws_open(const char *url); int jdh_ws_state(int id); int jdh_ws_send(int id, const void *data, int n, int text);
int jdh_ws_peek(int id); int jdh_ws_recv(int id, void *buf, int n); void jdh_ws_close(int id); int jdh_ws_ping(int id); int jdh_ws_rtt(int id);
int jdh_srv_listen(int port, int flags); int jdh_srv_ws(int sid); int jdh_srv_next(int sid); void jdh_srv_close(int sid);
int jdh_req_info(int id, int what, char *out, int n); int jdh_req_respond(int rid, int status, const char *headers, const void *body, int n);
int jdh_req_size(int rid); int jdh_req_read(int rid, int offset, void *buf, int n);
int jdh_srv_listen_tls(int port, int flags, const char *pfx, const char *password); int jdh_srv_limit(int sid, int max_bytes, int per_sec);
int jdh_srv_cors(int sid, const char *origins); long long jdh_srv_static_count(int sid); int jdh_srv_tls_reloads(int sid); int jdh_srv_timing(int sid, int *avg, int *p95, int *slow, char *path, int pn);
#if !defined(_WIN32) && !defined(JB_WASM)
const char *jb_tls_error(void);
#endif
#ifndef JB_WASM
const char *jdh_tls_why(void);   /* 인증서를 읽지 못한 까닭 (없으면 NULL) */
#endif
extern const unsigned char *proj_bytes(const char *path, size_t *len);
int jdh_srv_serve(int sid, const char *pre, const char *disk, int nf, const char *const *rels, const unsigned char *const *bufs, const size_t *lens);
int jdh_http_request(const char *method, const char *url, const char *headers, const void *body, int n); int jdh_http_status(int id); int jdh_http_size(int id);
int jdh_http_read(int id, int offset, void *buf, int n); void jdh_http_close(int id);

static int32_t i32(double x) { if (!isfinite(x)) return 0; double t = fmod(trunc(x), 4294967296.0); if (t < 0) t += 4294967296.0; return (int32_t)(uint32_t)t; }
typedef struct { char *name; Value v; } PEv;
typedef struct { int id, done, isErr; Value v; char *msg; } PRet;
typedef struct Peer {
    const char *name; int kind;   /* 1 WebSocket · 2 자식 프로세스 · 3 서버 (zer.host) */
    char *url;   /* zer.connect 의 주소 (zer.reconnect 가 씀) */
    char **routes; int nroutes;   /* zer.route 로 정한 HTTP 경로 (있으면 맞지 않는 요청은 404) */
    struct PTimer { char *name; long long every, next; int repeat; } *tm; int ntm;   /* 서버 타이머 (zer.every · after · stopTimer) → receive 에 ["timer", 0, 이름, 0, 0] */
    int srv, port, tls, maxClients, maxPacket, perSec; long long recvN, sentN, httpN, blockedN, t0, lastPing; int *conns; int nconns; Value *hq; int *hqn, nhq; long long hqb; struct HPend { int req, ws; char *id, *hdr; } *pend; int npend;   /* 서버: 연결 · 받은 것 · 답할 ask */
    int ws, st;                    /* st: 0 여는 중 · 1 열림 · 2 닫힘 */
    int rtt, wantPing; long long cPing;   /* 클라이언트 (connect · spawn) 의 zer.ping: 처음 물은 뒤부터 2초마다 {"t":"ping","v":시각} → {"t":"pong"} 으로 잼 · -1 = 모름 */
    pthread_mutex_t mu; char **lines; int nlines;   /* 프로세스가 보낸 줄 (읽기 스레드가 넣음) */
    PEv *q; int nq; PRet *rets; int nrets; int seq;
#ifdef _WIN32
    HANDLE proc, in, out;
#else
    pid_t pid; int in, out;
#endif
} Peer;
static Peer **PEERS; static int NPEERS;
static Peer *peerFind(const char *nm) { for (int i = 0; i < NPEERS; i++) if (!strcmp(PEERS[i]->name, nm)) return PEERS[i]; return NULL; }

/* ---- 메시지 읽기: 맨 바깥 { } 의 키 → 값 자리 (문자열 · 중첩은 건너뜀) ---- */
static const char *jskip(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p == '"') { p++; while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; } return *p ? p + 1 : p; }
    if (*p == '[' || *p == '{') { int d = 0; do { if (*p == '"') { p = jskip(p); continue; } if (*p == '[' || *p == '{') d++; else if (*p == ']' || *p == '}') d--; if (*p) p++; } while (*p && d > 0); return p; }
    while (*p && *p != ',' && *p != '}' && *p != ']') p++;
    return p;
}
/* key 의 값 글자 (malloc) · 없으면 NULL */
static char *jfield(const char *s, const char *key) {
    const char *p = s; while (*p == ' ' || *p == '\t') p++; if (*p != '{') return NULL; p++;
    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',') p++;
        if (*p != '"') return NULL;
        const char *k = p + 1, *ke = jskip(p) - 1; p = ke + 1;
        while (*p == ' ' || *p == '\t') p++; if (*p != ':') return NULL; p++;
        while (*p == ' ' || *p == '\t') p++;
        const char *v = p, *ve = jskip(p); p = ve;
        if ((size_t)(ke - k) == strlen(key) && !strncmp(k, key, ke - k)) { size_t n = ve - v; char *o = malloc(n + 1); memcpy(o, v, n); o[n] = 0; return o; }
        if (!*p || *p == '}') return NULL;
    }
}
static char *jstr(const char *s, const char *key) {   /* 문자열 값 (\" \\ \n 만 풂) */
    char *f = jfield(s, key); if (!f || f[0] != '"') { free(f); return NULL; }
    char *o = malloc(strlen(f) + 1), *w = o;
    for (const char *r = f + 1; *r && *r != '"'; r++) { if (*r == '\\' && r[1]) { r++; *w++ = *r == 'n' ? '\n' : *r == 't' ? '\t' : *r; } else *w++ = *r; }
    *w = 0; free(f); return o;
}
/* 받은 JSON 의 { } (객체) → [["이름", 값], …] (이름 · 값 짝) — compound 에서 c["이름"] 으로 꺼냄 (웹 판 objPairs 와 같음) */
#define JSON_DEEP 256   /* [ · { 를 겹칠 수 있는 깊이 ({ } 하나 = [ ] 두 겹 · value.c 는 512) */
typedef struct { char *b; size_t n, cap; int deep; } JB_;
static void jbPut(JB_ *o, const char *s, size_t n) { while (o->n + n + 1 > o->cap) { o->cap = o->cap ? o->cap * 2 : 256; o->b = realloc(o->b, o->cap); } memcpy(o->b + o->n, s, n); o->n += n; o->b[o->n] = 0; }
static const char *jpVal(const char *p, JB_ *o);
static const char *jpWs(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }
static const char *jpVal1(const char *p, JB_ *o);
static const char *jpVal(const char *p, JB_ *o) {   /* 너무 깊으면 끝으로 — 닫히지 않은 글이 되어 json_parse 가 받지 않음 */
    if (++o->deep > JSON_DEEP) return p + strlen(p);
    p = jpVal1(p, o); o->deep--; return p;
}
static const char *jpVal1(const char *p, JB_ *o) {
    p = jpWs(p);
    if (*p == '"') { const char *e = jskip(p); jbPut(o, p, (size_t)(e - p)); return e; }
    if (*p == '[') {
        jbPut(o, "[", 1); p = jpWs(p + 1);
        if (*p == ']') { jbPut(o, "]", 1); return p + 1; }
        for (;;) { p = jpVal(p, o); p = jpWs(p); if (*p == ',') { jbPut(o, ",", 1); p++; continue; } if (*p == ']') { jbPut(o, "]", 1); return p + 1; } return p; }
    }
    if (*p == '{') {
        jbPut(o, "[", 1); p = jpWs(p + 1);
        if (*p == '}') { jbPut(o, "]", 1); return p + 1; }
        for (int first = 1;; first = 0) {
            p = jpWs(p); if (*p != '"') return p;
            const char *e = jskip(p);
            if (!first) jbPut(o, ",", 1);
            jbPut(o, "[", 1); jbPut(o, p, (size_t)(e - p)); jbPut(o, ",", 1);
            p = jpWs(e); if (*p == ':') p++;
            p = jpVal(p, o); jbPut(o, "]", 1);
            p = jpWs(p); if (*p == ',') { p++; continue; } if (*p == '}') { jbPut(o, "]", 1); return p + 1; } return p;
        }
    }
    const char *e = p; while (*e && *e != ',' && *e != ']' && *e != '}' && *e != ' ' && *e != '\t' && *e != '\r' && *e != '\n') e++;
    jbPut(o, p, (size_t)(e - p)); return e;
}
static char *objPairs(const char *s) { if (!s || !strchr(s, '{')) return NULL; JB_ o = {0}; jpVal(s, &o); return o.b; }
char *jb_obj_pairs(const char *s) { return objPairs(s); }   /* fromJson (builtins · run.c) 도 같은 규칙 */
static int jparseP(const char *s, Value *v) { char *t = objPairs(s); int r = json_parse(t ? t : s, v); free(t); return r; }
/* 남이 보낸 값 글자가 온전한 JSON 하나인지 — 그대로 다른 메시지에 끼워 넣어도 되는지 (짝이 안 맞는 괄호 · 닫히지 않은 따옴표로 다른 칸을 지어내지 못하게) */
static const char *jokStr(const char *p) {
    for (p++; *p != '"'; p++) {
        if ((unsigned char)*p < 0x20) return NULL;
        if (*p == '\\' && !*++p) return NULL;
    }
    return p + 1;
}
static const char *jokVal(const char *p, int deep) {
    p = jpWs(p);
    if (*p == '"') return jokStr(p);
    if (*p == '[' || *p == '{') {
        char end = *p == '[' ? ']' : '}'; if (deep >= JSON_DEEP) return NULL;
        p = jpWs(p + 1); if (*p == end) return p + 1;
        for (;;) {
            if (end == '}') { p = jpWs(p); if (*p != '"' || !(p = jokStr(p))) return NULL; p = jpWs(p); if (*p++ != ':') return NULL; }
            if (!(p = jokVal(p, deep + 1))) return NULL;
            p = jpWs(p); if (*p == end) return p + 1;
            if (*p++ != ',') return NULL;
        }
    }
    const char *e = p; while ((*e >= '0' && *e <= '9') || (*e >= 'a' && *e <= 'z') || *e == '-' || *e == '+' || *e == '.' || *e == 'E') e++;
    return e > p ? e : NULL;
}
int peer_jok(const char *s) { const char *p = s ? jokVal(s, 0) : NULL; return p && !*jpWs(p); }
static long long pmsNow(void);
static int peerHandle(Peer *P, const char *line) {   /* 한 메시지 → 답 · 알림 */
    char *t = jstr(line, "t"); if (!t) return 0;
    char *vs = jfield(line, "v"); Value v = v_num(0); int bad = 0;
    if (vs) { int ok = jparseP(vs, &v); if (ok <= 0) { bad = 1; v = v_num(0); } }
    if (!strcmp(t, "ret") || !strcmp(t, "err")) {
        char *ids = jfield(line, "id"); int id = ids ? atoi(ids) : -1; free(ids);
        for (int i = 0; i < P->nrets; i++) if (P->rets[i].id == id && !P->rets[i].done) {
            PRet *r = &P->rets[i]; r->done = 1;
            if (!strcmp(t, "err")) { r->isErr = 1; r->msg = jstr(line, "msg"); if (!r->msg) r->msg = jb_strdup("오류"); v_free(&v); }
            else if (bad) { r->isErr = 1; r->msg = jb_strdup("답에 { } (객체) 가 있습니다 — [ ] · 숫자 · 문자열 · true/false · null 만 씁니다"); }
            else r->v = v;
            break;
        }
    } else if (!strcmp(t, "pong")) {   /* zer.ping — 우리가 보낸 시각을 그대로 돌려받음 */
        if (vs) { long long d = pmsNow() - atoll(vs); if (d >= 0 && d < 600000) { pthread_mutex_lock(&P->mu); P->rtt = (int)d; pthread_mutex_unlock(&P->mu); } }
        v_free(&v);
    } else if (!strcmp(t, "ev") && !bad && P->nq < 10000) {
        char *nm = jstr(line, "name");
        if (nm) { P->q = jb_realloc(P->q, sizeof(PEv) * (P->nq + 1)); P->q[P->nq].name = nm; P->q[P->nq].v = v; P->nq++; } else v_free(&v);
    } else v_free(&v);
    free(t); free(vs); return 1;
}
/* 들어온 것을 모두 처리 */
static void hostPump(Peer *P);
static void peerSend(Peer *P, const char *s);
static void peerPump(Peer *P) {
    if (P->kind == 3) { hostPump(P); return; }
    if (P->wantPing && P->st == 1) { long long now = pmsNow(); if (now - P->cPing >= 2000) { char m[64]; P->cPing = now; snprintf(m, sizeof m, "{\"t\":\"ping\",\"v\":%lld}", now); peerSend(P, m); } }
    if (P->kind == 1) {
        int s = jdh_ws_state(P->ws); P->st = s == 1 ? 1 : s == 0 ? 0 : 2;
        for (int n; (n = jdh_ws_peek(P->ws)) >= 0; ) { char *b = malloc(n + 1); jdh_ws_recv(P->ws, b, n); b[n] = 0; peerHandle(P, b); free(b); }
    } else {
        pthread_mutex_lock(&P->mu); char **ls = P->lines; int n = P->nlines; P->lines = NULL; P->nlines = 0; pthread_mutex_unlock(&P->mu);
        for (int i = 0; i < n; i++) { peerHandle(P, ls[i]); free(ls[i]); }
        free(ls);
    }
}
static void peerSend(Peer *P, const char *s) {
    if (P->kind == 1) { jdh_ws_send(P->ws, s, (int)strlen(s), 1); return; }
    size_t n = strlen(s); char *b = malloc(n + 2); memcpy(b, s, n); b[n] = '\n'; b[n + 1] = 0;
#ifdef _WIN32
    DWORD w; if (!WriteFile(P->in, b, (DWORD)(n + 1), &w, NULL)) P->st = 2;
#else
    if (write(P->in, b, n + 1) < 0) P->st = 2;
#endif
    free(b);
}
/* 자식 프로세스의 표준 출력 → 줄 */
static int isPong(const char *s) {   /* {"t":"pong",…} 만 — 이름이 pong 인 알림은 아님 */
    const char *t = strstr(s, "\"t\""); if (!t) return 0;
    t += 3; while (*t == ' ') t++; if (*t != ':') return 0; t++; while (*t == ' ') t++;
    return !strncmp(t, "\"pong\"", 6);
}
static void *readerThread(void *a) {
    Peer *P = a; char buf[4096]; char *acc = NULL; size_t al = 0;
    for (;;) {
#ifdef _WIN32
        DWORD n = 0; if (!ReadFile(P->out, buf, sizeof buf, &n, NULL) || !n) break;
#else
        ssize_t n = read(P->out, buf, sizeof buf); if (n <= 0) break;
#endif
        acc = realloc(acc, al + n + 1); memcpy(acc + al, buf, n); al += n; acc[al] = 0;
        char *s = acc, *e;
        while ((e = memchr(s, '\n', al - (s - acc)))) {
            *e = 0; if (e > s && e[-1] == '\r') e[-1] = 0;
            if (*s && strlen(s) < 120 && isPong(s)) { char *v = strstr(s, "\"v\""); v = v ? strchr(v + 3, ':') : NULL; if (v) { long long d = pmsNow() - atoll(v + 1); pthread_mutex_lock(&P->mu); if (d >= 0 && d < 600000) P->rtt = (int)d; pthread_mutex_unlock(&P->mu); s = e + 1; continue; } }   /* zer.ping 의 pong — 받은 자리에서 잼 */
            if (*s) { pthread_mutex_lock(&P->mu); P->lines = realloc(P->lines, sizeof(char*) * (P->nlines + 1)); P->lines[P->nlines++] = jb_strdup(s); pthread_mutex_unlock(&P->mu); }
            s = e + 1;
        }
        al -= s - acc; memmove(acc, s, al);
    }
    free(acc); P->st = 2; return NULL;
}
static char **LASTN, **LASTU; static int NLAST;   /* 닫은 연결의 이름 → 주소 (zer.disconnect 뒤에도 zer.reconnect 가 됨) */
static void lastSet(const char *nm, const char *url) {
    for (int i = 0; i < NLAST; i++) if (!strcmp(LASTN[i], nm)) { free(LASTU[i]); LASTU[i] = jb_strdup(url); return; }
    LASTN = jb_realloc(LASTN, sizeof(char *) * (NLAST + 1)); LASTU = jb_realloc(LASTU, sizeof(char *) * (NLAST + 1)); LASTN[NLAST] = jb_strdup(nm); LASTU[NLAST++] = jb_strdup(url);
}
static const char *lastGet(const char *nm) { for (int i = 0; i < NLAST; i++) if (!strcmp(LASTN[i], nm)) return LASTU[i]; return NULL; }
#ifndef JB_WASM
static void pbClose(int port);
#endif
static void peerClose(const char *nm) {
    for (int i = 0; i < NPEERS; i++) if (!strcmp(PEERS[i]->name, nm)) {
        Peer *P = PEERS[i]; P->st = 2;
        if (P->kind == 1) { jdh_ws_close(P->ws); if (P->url) lastSet(P->name, P->url); }
        else if (P->kind == 3) {
            for (int k = 0; k < P->nconns; k++) jdh_ws_close(P->conns[k]); P->nconns = 0; if (P->srv > 0) jdh_srv_close(P->srv); P->srv = 0;
#ifndef JB_WASM
            pbClose(P->port);
#endif
        }
        else {
#ifdef _WIN32
            CloseHandle(P->in); TerminateProcess(P->proc, 0); CloseHandle(P->proc);
#elif !defined(JB_WASM)
            close(P->in); kill(P->pid, SIGTERM); waitpid(P->pid, NULL, WNOHANG);
#endif
        }
        PEERS[i] = PEERS[--NPEERS];   /* 읽기 스레드가 아직 쓸 수 있어 Peer 자체는 놓아 둠 */
        return;
    }
}
void peer_close_all(void) { while (NPEERS) peerClose(PEERS[0]->name); }
static Peer *peerNew(const char *nm, int kind) {
    peerClose(nm);
    Peer *P = jb_calloc(sizeof(Peer)); P->name = jb_strdup(nm); P->kind = kind; P->rtt = -1; pthread_mutex_init(&P->mu, NULL);
    PEERS = jb_realloc(PEERS, sizeof(Peer*) * (NPEERS + 1)); PEERS[NPEERS++] = P; return P;
}
static Peer *peerOf(const char *nm, Node *c) { Peer *P = peerFind(nm); if (!P) RT(c, "'%s' 연결이 없습니다 — 먼저 zer.connect(\"%s\", \"ws://…\") 로 접속하십시오", nm, nm); return P; }
/* 받은 값 → 받는 변수의 형식 (에디터의 peerVal 과 같은 문구) */
static Value peerVal(Value v, Info *info, Node *c) {
    int ty = info->ty;
    if (isRec(ty)) { Value r; if (rec_from(v, ty, &r)) { v_free(&v); return r; } char *j = json_of(v); RT(c, "답 %s 은(는) %s 이(가) 아니라 변수 '%s' 에 넣을 수 없습니다 (필드 이름과 형식이 맞아야 함)", j, ty_name(ty), c->asName); }   /* */
    if (ty == TY_COMPOUND) { if (v.k == V_LIST) { l_mut(&v); v.u.l->comp = 1; return v; } Value l = v_list(1); list_push(l.u.l, v); return l; }
    if (ty == TY_LIST) {
        if (v.k != V_LIST) { Value l = v_list(0); list_push(l.u.l, v); return l; }
        for (int i = 0; i < v.u.l->n; i++) if (v.u.l->items[i].k == V_LIST) { char *j = json_of(v); RT(c, "답 %s 은(는) 안에 목록이 있어 list 변수에 넣을 수 없습니다 — compound 를 쓰십시오", j); }
        l_mut(&v); v.u.l->comp = 0; return v;
    }
    if (ty == TY_STRING) { if (v.k != V_STR) { char *j = json_of(v); RT(c, "답 %s 은(는) 문자열이 아니라 string 변수 '%s' 에 넣을 수 없습니다", j, c->asName); } return v; }
    if (v.k != V_NUM) { char *j = json_of(v); RT(c, "답 %s 은(는) 숫자가 아니라 %s 변수 '%s' 에 넣을 수 없습니다", j, ty_name(ty), c->asName); }
    if (ty == TY_INT) return v_num((double)i32(v.u.n));
    if (ty == TY_BIT) return v_num(v.u.n != 0);
    return v;
}
static int sleepTick(Env *env, Node *c) { extern int rt_peer_sleep(double ms, Env *env, Node *c); return rt_peer_sleep(8, env, c); }

/* ---- 서버 (zer.host) — 클라이언트는 zer.connect (웹 · HTML · APK · EXE) 나 sdk/bridge 의 같은 규약 ----
 *   받은 것 = [종류, 연결번호, 이름, 값, 요청번호] (compound): "open" (이름 = 보낸 곳) · "close" · "ev" (이름 = 알림) · "call" (이름 = 함수 · 값 = [인자] · 요청번호 → zer.reply) */
#define HQ_BYTES (64ll << 20)
static Value hqTake(Peer *P, int i) {   /* 받은 줄에서 i 번째를 뺌 */
    Value l = P->hq[i]; P->hqb -= P->hqn[i];
    memmove(P->hq + i, P->hq + i + 1, sizeof(Value) * (P->nhq - i - 1)); memmove(P->hqn + i, P->hqn + i + 1, sizeof(int) * (P->nhq - i - 1)); P->nhq--; return l;
}
static int HQSZ;   /* 지금 넣는 것의 글자 수 (hostMsg · http 가 정함) */
static void hostPush(Peer *P, const char *kind, int ws, const char *name, Value v, int req) {
    while (P->nhq && (P->nhq >= 10000 || P->hqb + HQSZ > HQ_BYTES)) { Value o = hqTake(P, 0); v_free(&o); }   /* 아무도 꺼내지 않는 것이 쌓이면 가장 오래된 것부터 버림 */
    Value l = v_list(1); list_push(l.u.l, v_str(kind)); list_push(l.u.l, v_num(ws)); list_push(l.u.l, v_str(name ? name : "")); list_push(l.u.l, v); list_push(l.u.l, v_num(req));
    P->hq = jb_realloc(P->hq, sizeof(Value) * (P->nhq + 1)); P->hqn = jb_realloc(P->hqn, sizeof(int) * (P->nhq + 1)); P->hqn[P->nhq] = HQSZ; P->hqb += HQSZ; P->hq[P->nhq++] = l;
}
static void hostSend(Peer *P, int ws, const char *m) { if (jdh_ws_send(ws, m, (int)strlen(m), 1)) P->sentN++; }
static long long pmsNow(void) {   /* 단조 시계 (ms) — 켜진 시간 · 핑 간격 */
#ifdef _WIN32
    return (long long)GetTickCount64();
#else
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}
/* ---- 서버 콘솔 · 강퇴 · 밴 (EXE · server.bat 창에 명령을 쳐 넣음) ----
 *   콘솔 줄: /help · /list · /kick 번호|id · /banip IP|번호 · /banid id|번호 · /unban IP|id · /bans 는 엔진이 처리 · 그 밖의 줄은 zer.receive 에 ["console", 0, 줄, 0, 0]
 *   밴 목록 = <실행 폴더>/data/bans.json ({"ip": [...], "id": [...]} · 서버를 다시 켜도 그대로) · id = zer.setId("srv", 연결번호, "id") 로 서버 코드가 붙인 이름 */
static const char *projRoot(void) { return P.root ? P.root : "."; }
static char **BIP, **BID; static int NBIP, NBID, BLOADED;
static struct CId { int ws; char *id; } *CIDS; static int NCIDS;
static pthread_mutex_t CMU = PTHREAD_MUTEX_INITIALIZER; static char **CLINES; static int NCLINES, CSTART;
static void ipOnly(const char *addr, char *ip, int n) { snprintf(ip, (size_t)n, "%s", addr); char *c = strrchr(ip, ':'); if (c && strchr(ip, '.')) *c = 0; }
static const char *cidOf(int ws) { for (int i = 0; i < NCIDS; i++) if (CIDS[i].ws == ws) return CIDS[i].id; return NULL; }
static void cidDrop(int ws) { for (int i = 0; i < NCIDS; i++) if (CIDS[i].ws == ws) { free(CIDS[i].id); CIDS[i] = CIDS[--NCIDS]; return; } }
static int inList(char **L, int n, const char *x) { for (int i = 0; i < n; i++) if (!strcmp(L[i], x)) return i; return -1; }
static void bansLoad(void) {
    if (BLOADED) return; BLOADED = 1;
    char *fp = jb_fmt("%s/data/bans.json", projRoot()); FILE *f = fopen(fp, "rb"); free(fp); if (!f) return;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); if (n <= 0 || n > (8 << 20)) { fclose(f); return; }
    char *t = jb_alloc((size_t)n + 1); size_t got = fread(t, 1, (size_t)n, f); t[got] = 0; fclose(f);
    char *o = objPairs(t); Value v; free(t);
    if (!o || json_parse(o, &v) <= 0 || v.k != V_LIST) { free(o); printf("⚠ data/bans.json 을 읽지 못했습니다 — 밴 목록 없이 시작합니다\n"); fflush(stdout); return; }
    free(o);
    for (int i = 0; i < v.u.l->n; i++) {
        Value *e = &v.u.l->items[i]; if (e->k != V_LIST || e->u.l->n != 2 || e->u.l->items[0].k != V_STR || e->u.l->items[1].k != V_LIST) continue;
        int isIp = !strcmp(e->u.l->items[0].u.s, "ip"); List *l = e->u.l->items[1].u.l;
        for (int k = 0; k < l->n; k++) if (l->items[k].k == V_STR) {
            if (isIp) { BIP = jb_realloc(BIP, sizeof(char*) * (NBIP + 1)); BIP[NBIP++] = jb_strdup(l->items[k].u.s); }
            else { BID = jb_realloc(BID, sizeof(char*) * (NBID + 1)); BID[NBID++] = jb_strdup(l->items[k].u.s); }
        }
    }
    v_free(&v);
}
static void bansSave(void) {
    char *d = jb_fmt("%s/data", projRoot());
#ifdef _WIN32
    CreateDirectoryA(d, NULL);
#elif !defined(JB_WASM)
    mkdir(d, 0755);
#endif
    free(d);
    char *t = jb_strdup("{\"ip\": [");
    for (int i = 0; i < NBIP; i++) { char *j = json_of(v_str(BIP[i])), *q = jb_fmt("%s%s%s", t, i ? ", " : "", j); free(j); free(t); t = q; }
    { char *q = jb_fmt("%s], \"id\": [", t); free(t); t = q; }
    for (int i = 0; i < NBID; i++) { char *j = json_of(v_str(BID[i])), *q = jb_fmt("%s%s%s", t, i ? ", " : "", j); free(j); free(t); t = q; }
    { char *q = jb_fmt("%s]}\n", t); free(t); t = q; }
    char *fp = jb_fmt("%s/data/bans.json", projRoot()), *tmp = jb_fmt("%s/data/bans.json.tmp", projRoot());
    FILE *f = fopen(tmp, "wb"); int ok = f && fwrite(t, 1, strlen(t), f) == strlen(t); if (f) ok &= fclose(f) == 0;
    if (ok && rename(tmp, fp) != 0) { remove(fp); ok = rename(tmp, fp) == 0; }
    if (!ok) { remove(tmp); printf("⚠ data/bans.json 에 저장하지 못했습니다 (밴은 이번 실행 동안만)\n"); fflush(stdout); }
    free(t); free(fp); free(tmp);
}
static int ipBanned(const char *addr) { char ip[96]; ipOnly(addr, ip, sizeof ip); bansLoad(); return inList(BIP, NBIP, ip) >= 0; }
static int idBanned(const char *id) { bansLoad(); return id && inList(BID, NBID, id) >= 0; }
static void hostDrop(Peer *S, int i, const char *why) {   /* 연결 i 를 끊음 (강퇴 · 밴) — 서버 코드는 "close" 를 받음 */
    int w = S->conns[i]; char addr[96] = ""; jdh_req_info(w, 3, addr, sizeof addr); const char *id = cidOf(w);
    printf("⛔ '%s' 연결 %d (%s%s%s) — %s\n", S->name, w, addr, id ? " · " : "", id ? id : "", why); fflush(stdout);
    jdh_ws_close(w); hostPush(S, "close", w, "", v_num(0), 0); cidDrop(w);
    for (int k = 0; k < S->npend; k++) if (S->pend[k].ws == w) { free(S->pend[k].id); S->pend[k--] = S->pend[--S->npend]; }
    S->conns[i] = S->conns[--S->nconns];
}
static void banSweep(void) {   /* 밴된 IP · id 의 연결을 모든 서버에서 끊음 */
    for (int q = 0; q < NPEERS; q++) { Peer *S = PEERS[q]; if (S->kind != 3 || S->srv <= 0) continue;
        for (int i = 0; i < S->nconns; i++) { char addr[96] = ""; jdh_req_info(S->conns[i], 3, addr, sizeof addr);
            if (ipBanned(addr)) { hostDrop(S, i--, "IP 밴"); S->blockedN++; }
            else if (idBanned(cidOf(S->conns[i]))) { hostDrop(S, i--, "id 밴"); S->blockedN++; } } }
}
static int connFind(Peer *S, const char *who, Peer **sp) {   /* "번호" 나 id → 연결 (S 가 없으면 모든 서버) · 없으면 0 */
    char *e; long n = strtol(who, &e, 10); int isNum = *who && !*e;
    for (int q = 0; q < NPEERS; q++) { Peer *T = PEERS[q]; if (T->kind != 3 || T->srv <= 0 || (S && T != S)) continue;
        for (int i = 0; i < T->nconns; i++) { const char *id = cidOf(T->conns[i]); if ((isNum && T->conns[i] == n) || (id && !strcmp(id, who))) { if (sp) *sp = T; return T->conns[i]; } } }
    return 0;
}
/* 밴 · 풀기 · 강퇴 — what: 'i' IP · 'd' id · 'k' 강퇴 · 'u' 풀기 · 돌려줌: 알림 글 (콘솔 · 오류 문구에 씀) */
static char *banDo(Peer *S, int what, const char *who) {
    bansLoad(); Peer *T = NULL; int w = *who ? connFind(S, who, &T) : 0;
    if (what == 'k') { if (!w) return jb_fmt("✖ 연결 '%s' 이(가) 없습니다 (/list 로 번호 · id 확인)", who); for (int i = 0; i < T->nconns; i++) if (T->conns[i] == w) hostDrop(T, i, "강퇴"); return NULL; }
    if (what == 'u') {
        int a = inList(BIP, NBIP, who), b = inList(BID, NBID, who); if (a < 0 && b < 0) return jb_fmt("✖ '%s' 은(는) 밴 목록에 없습니다 (/bans)", who);
        if (a >= 0) { free(BIP[a]); BIP[a] = BIP[--NBIP]; } if (b >= 0) { free(BID[b]); BID[b] = BID[--NBID]; }
        bansSave(); printf("✔ 밴 풀림: %s\n", who); fflush(stdout); return NULL;
    }
    char val[96];
    if (what == 'i') { if (w) { char addr[96] = ""; jdh_req_info(w, 3, addr, sizeof addr); ipOnly(addr, val, sizeof val); } else snprintf(val, sizeof val, "%s", who);
        if (!val[0] || (!strchr(val, '.') && !strchr(val, ':'))) return jb_fmt("✖ '%s' 은(는) IP 도 연결번호도 아닙니다 (예: /banip 192.168.0.12 · /banip 3)", who); }
    else { const char *id = w ? cidOf(w) : NULL; snprintf(val, sizeof val, "%s", id ? id : who); if (!val[0]) return jb_fmt("✖ id 가 비었습니다"); }
    char ***L = what == 'i' ? &BIP : &BID; int *N = what == 'i' ? &NBIP : &NBID;
    if (inList(*L, *N, val) < 0) { *L = jb_realloc(*L, sizeof(char*) * (*N + 1)); (*L)[(*N)++] = jb_strdup(val); bansSave(); }
    printf("⛔ %s 밴: %s\n", what == 'i' ? "IP" : "id", val); fflush(stdout); banSweep(); return NULL;
}
#ifndef JB_WASM
static void *consoleThread(void *a) {   /* 표준 입력 한 줄씩 → CLINES (창이 없거나 NUL 이면 바로 끝남) */
    (void)a;
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE); DWORD md;
    if (h && h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &md)) {   /* 콘솔 창: 한글이 깨지지 않게 UTF-16 으로 읽음 */
        wchar_t wb[1024]; char *acc = jb_strdup("");
        for (;;) { DWORD got = 0; if (!ReadConsoleW(h, wb, 1023, &got, NULL) || !got) break; wb[got] = 0;
            int n = WideCharToMultiByte(CP_UTF8, 0, wb, -1, NULL, 0, NULL, NULL); char *u = jb_alloc((size_t)n + 1); WideCharToMultiByte(CP_UTF8, 0, wb, -1, u, n, NULL, NULL);
            char *q = jb_fmt("%s%s", acc, u); free(acc); free(u); acc = q;
            for (char *nl; (nl = strchr(acc, '\n')); ) { *nl = 0; size_t L = strlen(acc); if (L && acc[L - 1] == '\r') acc[L - 1] = 0;
                pthread_mutex_lock(&CMU); CLINES = jb_realloc(CLINES, sizeof(char*) * (NCLINES + 1)); CLINES[NCLINES++] = jb_strdup(acc); pthread_mutex_unlock(&CMU);
                char *r = jb_strdup(nl + 1); free(acc); acc = r; } }
        free(acc); return NULL;
    }
#endif
    char buf[4096];
    while (fgets(buf, sizeof buf, stdin)) { size_t L = strlen(buf); while (L && (buf[L - 1] == '\n' || buf[L - 1] == '\r')) buf[--L] = 0;
        pthread_mutex_lock(&CMU); CLINES = jb_realloc(CLINES, sizeof(char*) * (NCLINES + 1)); CLINES[NCLINES++] = jb_strdup(buf); pthread_mutex_unlock(&CMU); }
    return NULL;
}
#endif
static void consoleStart(void) {
#ifndef JB_WASM
    if (CSTART || RT_OPT.debug) return; CSTART = 1;   /* --debug 는 표준 입력을 디버거가 씀 */
    pthread_t th; pthread_create(&th, NULL, consoleThread, NULL); pthread_detach(th);
    printf("  콘솔 명령: /help · /list · /kick · /banip · /banid · /unban · /bans (그 밖의 줄은 zer.receive 에 [\"console\", 0, 줄, 0, 0])\n"); fflush(stdout);
#endif
}
static void consoleCmd(const char *line) {
    char cmd[32] = ""; const char *a = line + 1; int L = 0; while (*a && *a != ' ' && L < 31) cmd[L++] = *a++; cmd[L] = 0; while (*a == ' ') a++;
    char arg[256]; snprintf(arg, sizeof arg, "%s", a); { size_t n = strlen(arg); while (n && arg[n - 1] == ' ') arg[--n] = 0; }
    char *msg = NULL;
    if (!strcmp(cmd, "help")) printf("  /list = 접속 목록 · /kick 번호|id = 강퇴 · /banip IP|번호 = IP 밴 · /banid id|번호 = id 밴 · /unban IP|id = 밴 풀기 · /bans = 밴 목록\n  그 밖의 줄은 서버 코드가 zer.receive 로 받음 ([\"console\", 0, 줄, 0, 0])\n");
    else if (!strcmp(cmd, "list")) {
        int any = 0;
        for (int q = 0; q < NPEERS; q++) { Peer *S = PEERS[q]; if (S->kind != 3 || S->srv <= 0) continue;
            printf("  서버 '%s' — 접속 %d\n", S->name, S->nconns);
            for (int i = 0; i < S->nconns; i++) { char addr[96] = ""; jdh_req_info(S->conns[i], 3, addr, sizeof addr); const char *id = cidOf(S->conns[i]); printf("    %d  %s  %s  %dms\n", S->conns[i], addr, id ? id : "-", jdh_ws_rtt(S->conns[i])); any = 1; } }
        if (!any) printf("  접속한 클라이언트가 없습니다\n");
    }
    else if (!strcmp(cmd, "bans")) { bansLoad(); printf("  IP 밴 %d · id 밴 %d\n", NBIP, NBID); for (int i = 0; i < NBIP; i++) printf("    ip  %s\n", BIP[i]); for (int i = 0; i < NBID; i++) printf("    id  %s\n", BID[i]); }
    else if (!arg[0]) printf("✖ /%s 다음에 대상을 씁니다 (/help)\n", cmd);
    else msg = banDo(NULL, !strcmp(cmd, "kick") ? 'k' : !strcmp(cmd, "banip") ? 'i' : !strcmp(cmd, "banid") ? 'd' : 'u', arg);
    if (msg) { printf("%s\n", msg); free(msg); }
    fflush(stdout);
}
static int isBuiltinCmd(const char *line) {
    static const char *B[] = {"help", "list", "kick", "banip", "banid", "unban", "bans", NULL};
    if (line[0] != '/') return 0;
    for (int i = 0; B[i]; i++) { size_t n = strlen(B[i]); if (!strncmp(line + 1, B[i], n) && (line[1 + n] == 0 || line[1 + n] == ' ')) return 1; }
    return 0;
}
static void consolePump(void) {   /* 콘솔 줄 → 내장 명령 또는 첫 서버의 받을 줄 */
    if (!NCLINES) return;
    pthread_mutex_lock(&CMU); char **ls = CLINES; int n = NCLINES; CLINES = NULL; NCLINES = 0; pthread_mutex_unlock(&CMU);
    for (int i = 0; i < n; i++) {
        if (isBuiltinCmd(ls[i])) consoleCmd(ls[i]);
        else if (ls[i][0]) { for (int q = 0; q < NPEERS; q++) if (PEERS[q]->kind == 3 && PEERS[q]->srv > 0) { hostPush(PEERS[q], "console", 0, ls[i], v_num(0), 0); break; } }
        free(ls[i]);
    }
    free(ls);
}
static void hostMsg(Peer *P, int ws, const char *line) {
    P->recvN++;
    char *t = jstr(line, "t"); if (!t) return;
    if (!strcmp(t, "call")) {
        char *id = jfield(line, "id"), *fn = jstr(line, "fn"), *as = jfield(line, "args"); Value a = v_list(1); int ok = 1;
        if (as) { Value x; if (jparseP(as, &x) <= 0) ok = 0; else if (x.k == V_LIST) { v_free(&a); a = x; a.u.l->comp = 1; } else list_push(a.u.l, x); }
        if (!ok || !fn) {
            char *m = jb_fmt("{\"t\":\"err\",\"id\":%s,\"msg\":\"인자에 { } (객체) 가 있습니다 — [ ] · 숫자 · 문자열 · true/false · null 만 씁니다\"}", id ? id : "0"); hostSend(P, ws, m); free(m);
            v_free(&a); free(id); free(fn); free(as); free(t); return;
        }
        int mine = 0, old = -1; for (int k = 0; k < P->npend; k++) if (P->pend[k].ws == ws) { mine++; if (old < 0 || P->pend[k].req < P->pend[old].req) old = k; }
        if (mine >= 1000) { free(P->pend[old].id); free(P->pend[old].hdr); P->pend[old] = P->pend[--P->npend]; }   /* 한 연결이 답 없는 물음을 끝없이 쌓지 못하게 */
        int req = ++P->seq;
        P->pend = jb_realloc(P->pend, sizeof(struct HPend) * (P->npend + 1)); P->pend[P->npend].req = req; P->pend[P->npend].ws = ws; P->pend[P->npend].id = id ? id : jb_strdup("0"); P->pend[P->npend].hdr = NULL; P->npend++;
        hostPush(P, "call", ws, fn, a, req); free(fn); free(as);
    } else if (!strcmp(t, "ping")) {   /* 클라이언트의 zer.ping — 받은 시각 (숫자) 을 그대로 돌려줌 · 받은 수에는 넣지 않음 */
        char *vs = jfield(line, "v"); char *m = jb_fmt("{\"t\":\"pong\",\"v\":%lld}", vs ? atoll(vs) : 0LL); jdh_ws_send(ws, m, (int)strlen(m), 1); free(m); free(vs); P->recvN--;
    } else if (!strcmp(t, "ev")) {
        char *nm = jstr(line, "name"), *vs = jfield(line, "v"); Value v = v_num(0);
        if (nm && (!vs || jparseP(vs, &v) > 0)) hostPush(P, "ev", ws, nm, v, 0);
        free(nm); free(vs);
    }
    free(t);
}
static void hostPump(Peer *P) {
    if (P->srv <= 0) return;
    consolePump();
    { long long now = pmsNow(); if (now - P->lastPing >= 2000) { P->lastPing = now; for (int k = 0; k < P->nconns; k++) jdh_ws_ping(P->conns[k]); } }   /* 2초마다 핑 (zer.ping) */
    { long long now = pmsNow();   /* 타이머: 때가 되면 받을 줄에 ["timer", 0, 이름, 0, 0] (늦어도 한 번만 · 몰아서 여러 번 넣지 않음) */
      for (int k = 0; k < P->ntm; k++) if (now >= P->tm[k].next) {
          hostPush(P, "timer", 0, P->tm[k].name, v_num(0), 0);
          if (P->tm[k].repeat) { P->tm[k].next += P->tm[k].every; if (P->tm[k].next <= now) P->tm[k].next = now + P->tm[k].every; }
          else { free(P->tm[k].name); P->tm[k--] = P->tm[--P->ntm]; }
      } }
    for (int r; (r = jdh_srv_next(P->srv)); ) {   /* HTTP: ["http", 0, 경로, [방법, 본문, 머리], 요청번호] → zer.reply · respond · replyErr */
        char meth[24] = "", path[4096] = ""; jdh_req_info(r, 0, meth, sizeof meth); jdh_req_info(r, 1, path, sizeof path);
        { char ra[96] = ""; jdh_req_info(r, 3, ra, sizeof ra); if (ipBanned(ra)) { const char *b = "banned"; jdh_req_respond(r, 403, "Content-Type: text/plain; charset=utf-8", b, (int)strlen(b)); P->blockedN++; continue; } }   /* IP 밴 */
        /* OPTIONS (미리 묻기) 는 엔진 (net.c) 이 CORS 정책대로 바로 답함 */
        int hn = jdh_req_info(r, 2, NULL, 0); char *hd = malloc(hn > 0 ? hn + 1 : 1); hd[0] = 0; if (hn > 0) jdh_req_info(r, 2, hd, hn + 1);
        int bn = jdh_req_size(r); char *bd = malloc(bn + 1); int got = bn > 0 ? jdh_req_read(r, 0, bd, bn) : 0; bd[got > 0 ? got : 0] = 0;
        const char *rk = NULL;   /* zer.route: "GET /api/x" · "/api/x" · "/api/*" (끝의 * = 그 아래 모두) — 맞는 것이 없으면 404 */
        if (P->nroutes) {
            size_t pl = strcspn(path, "?");
            for (int q = 0; q < P->nroutes && !rk; q++) {
                const char *R = P->routes[q], *sp = strchr(R, ' '), *rp = R;
                if (sp && R[0] != '/') { if ((size_t)(sp - R) != strlen(meth) || strncmp(R, meth, sp - R)) continue; rp = sp + 1; }
                size_t rl = strlen(rp);
                if (rl && rp[rl - 1] == '*' ? (pl >= rl - 1 && !strncmp(path, rp, rl - 1)) : (pl == rl && !strncmp(path, rp, rl))) rk = R;
            }
            if (!rk) { const char *nf = "not found"; jdh_req_respond(r, 404, "Content-Type: text/plain; charset=utf-8", nf, (int)strlen(nf)); free(hd); free(bd); continue; }
        }
        Value info = v_list(1); list_push(info.u.l, v_str(meth)); list_push(info.u.l, v_str(bd)); list_push(info.u.l, v_str(hd)); list_push(info.u.l, v_str(path)); free(hd); free(bd);
        int req = ++P->seq;
        P->pend = jb_realloc(P->pend, sizeof(struct HPend) * (P->npend + 1)); P->pend[P->npend].req = req; P->pend[P->npend].ws = -r; P->pend[P->npend].id = NULL; P->pend[P->npend].hdr = NULL; P->npend++;
        P->httpN++; HQSZ = hn + bn; hostPush(P, "http", 0, rk ? rk : path, info, req); HQSZ = 0;
    }
    for (int w; (w = jdh_srv_ws(P->srv)); ) {
        char addr[96] = ""; jdh_req_info(w, 3, addr, sizeof addr);
        if (P->maxClients > 0 && P->nconns >= P->maxClients) { jdh_ws_close(w); P->blockedN++; continue; }
        if (ipBanned(addr)) { jdh_ws_close(w); P->blockedN++; printf("⛔ '%s' — 밴된 IP %s 의 접속을 막았습니다\n", P->name, addr); fflush(stdout); continue; }   /* serverSettings.json 의 maxClients — 넘으면 받자마자 닫음 */
        P->conns = jb_realloc(P->conns, sizeof(int) * (P->nconns + 1)); P->conns[P->nconns++] = w;
        jdh_ws_ping(w);   /* 접속하자마자 한 번 (zer.ping 이 빨리 값을 가짐) */
        hostPush(P, "open", w, addr, v_num(0), 0);
    }
    for (int i = 0; i < P->nconns; i++) {
        int w = P->conns[i];
        for (int n; (n = jdh_ws_peek(w)) >= 0; ) { char *b = malloc(n + 1); jdh_ws_recv(w, b, n); b[n] = 0; HQSZ = n; hostMsg(P, w, b); HQSZ = 0; free(b); }
        if (jdh_ws_state(w) != 1) {
            jdh_ws_close(w); hostPush(P, "close", w, "", v_num(0), 0); cidDrop(w);
            for (int k = 0; k < P->npend; k++) if (P->pend[k].ws == w) { free(P->pend[k].id); P->pend[k--] = P->pend[--P->npend]; }
            P->conns[i--] = P->conns[--P->nconns];
        }
    }
}
/* 서버 설정 파일 serverSettings.json (프로젝트 최상위 · { } 꼴 · 없으면 기본값) — zer.start 는 모두 · zer.host · hostTls 는 port · pfx 를 뺀 나머지
 *   {"port": 7000, "host": "0.0.0.0", "pfx": "", "password": "", "maxPacket": 0, "perSec": 0, "maxClients": 0}
 *   "cert": "fullchain.pem", "key": "privkey.pem" = PEM 인증서 (Let's Encrypt) — pfx 대신 · 디스크의 파일이 바뀌면 다시 읽음
 *   "upnp": true = PortBreaker — 켤 때 공유기에 포트를 열고 (UPnP · TCP · 2시간 · 켜진 동안 다시) 끌 때 닫음 (EXE 만 · 기본 false)
 *   host = "0.0.0.0" (같은 네트워크도) · "127.0.0.1" / "localhost" (이 PC 만) · maxPacket = HTTP 본문 · 메시지 최대 바이트 (0 = 16MB) · perSec = 초당 새 접속 (IP 마다) · 메시지 (연결마다) · maxClients = 동시 접속 (0 = 제한 없음) */
typedef struct { int found, port, local, maxPacket, perSec, maxClients, upnp; char *pfx, *pw, *cert, *key; } SrvSet;
static void srvSettings(SrvSet *S, Node *c) {
    memset(S, 0, sizeof *S); S->port = 7000;
    /* EXE 옆의 serverSettings.json 이 먼저 (서버 EXE 를 다시 만들지 않고 설정만 고침) · 없으면 프로젝트에 든 것 */
    char *disk = NULL;
    { char *fp = jb_fmt("%s/serverSettings.json", JB_EXE_DIR ? JB_EXE_DIR : "."); FILE *f = fopen(fp, "rb"); free(fp);
      if (f) { fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); if (n >= 0 && n < (1 << 20)) { disk = jb_alloc((size_t)n + 1); size_t got = fread(disk, 1, (size_t)n, f); disk[got] = 0; } fclose(f); } }
    const char *t = disk ? disk : proj_text("serverSettings.json"); if (!t) return;
    if ((unsigned char)t[0] == 0xEF && (unsigned char)t[1] == 0xBB && (unsigned char)t[2] == 0xBF) t += 3;
    S->found = 1;
    Value v; char *o = objPairs(t);
    if (!o || json_parse(o, &v) <= 0 || v.k != V_LIST) { free(o); RT(c, "serverSettings.json 을 읽지 못했습니다 — { \"port\": 7000, \"maxPacket\": 1048576 } 꼴의 JSON 이어야 합니다"); }
    free(o); free(disk);
    for (int i = 0; i < v.u.l->n; i++) {
        Value *e = &v.u.l->items[i]; if (e->k != V_LIST || e->u.l->n != 2 || e->u.l->items[0].k != V_STR) continue;
        const char *k = e->u.l->items[0].u.s; Value *x = &e->u.l->items[1];
        int num = x->k == V_NUM; double d = num ? x->u.n : 0; const char *str = x->k == V_STR ? x->u.s : NULL;
        if (!strcmp(k, "port")) { if (!num || d < 1 || d > 65535) RT(c, "serverSettings.json 의 port 는 1 ~ 65535 입니다"); S->port = (int)d; }
        else if (!strcmp(k, "host")) { if (!str) RT(c, "serverSettings.json 의 host 는 \"0.0.0.0\" (같은 네트워크도) 또는 \"127.0.0.1\" (이 PC 만) 입니다"); S->local = !strcmp(str, "127.0.0.1") || !strcmp(str, "localhost"); }
        else if (!strcmp(k, "pfx")) { if (str && *str) S->pfx = jb_strdup(str); }
        else if (!strcmp(k, "password")) { if (str) S->pw = jb_strdup(str); }
        else if (!strcmp(k, "cert")) { if (str && *str) S->cert = jb_strdup(str); }
        else if (!strcmp(k, "key")) { if (str && *str) S->key = jb_strdup(str); }
        else if (!strcmp(k, "upnp")) { if (!num || (d != 0 && d != 1)) RT(c, "serverSettings.json 의 upnp 는 true 또는 false 입니다"); S->upnp = (int)d; }
        else if (!strcmp(k, "maxPacket") || !strcmp(k, "perSec") || !strcmp(k, "maxClients")) {
            if (!num || d < 0) RT(c, "serverSettings.json 의 %s 는 0 이상의 수입니다 (0 = 기본 · 제한 없음)", k);
            if (!strcmp(k, "maxPacket")) { if (d > 16777216) RT(c, "serverSettings.json 의 maxPacket 은 16777216 (16MB) 까지입니다"); S->maxPacket = (int)d; }
            else if (!strcmp(k, "perSec")) S->perSec = (int)d; else S->maxClients = (int)d;
        }
        else RT(c, "serverSettings.json 에 모르는 항목 '%s' 이(가) 있습니다 (port · host · pfx · password · cert · key · maxPacket · perSec · maxClients · upnp)", k);
    }
    v_free(&v);
    if (S->cert && S->pfx) RT(c, "serverSettings.json 에 pfx 와 cert 를 같이 쓸 수 없습니다 — .pfx 하나 또는 cert (PEM 인증서) + key (PEM 개인 키)");
    if (!!S->cert != !!S->key) RT(c, "serverSettings.json 의 cert (PEM 인증서) 와 key (PEM 개인 키) 는 같이 씁니다 (예: \"cert\": \"fullchain.pem\", \"key\": \"privkey.pem\")");
    if (S->cert) { S->pfx = S->cert; free(S->pw); S->pw = S->key; S->cert = S->key = NULL; }   /* net.c 는 내용으로 PEM 을 알아봄 (pw 자리 = 개인 키 파일) */
}
/* ---- PortBreaker: serverSettings.json 의 "upnp": true (EXE 만 · upnp.c) — 서버를 열면 뒤에서 공유기에 포트를 열고 · 50분마다 다시 · 닫거나 끝날 때 지움 ---- */
#ifndef JB_WASM
#include "upnp.h"
#define NPBM 8
static struct { int port, on, gen; PbGw g; } PBM[NPBM];
static pthread_mutex_t PBMU = PTHREAD_MUTEX_INITIALIZER; static int PBGEN, PBHOOK;
static void pbUnmapAll(void) {
    pthread_mutex_lock(&PBMU);
    for (int i = 0; i < NPBM; i++) if (PBM[i].on == 2) { PBM[i].on = 0; pb_del(&PBM[i].g, "TCP", PBM[i].port); }
    for (int i = 0; i < NPBM; i++) PBM[i].on = 0;
    pthread_mutex_unlock(&PBMU);
}
#ifdef _WIN32
static BOOL WINAPI pbCtrl(DWORD t) { (void)t; pbUnmapAll(); return FALSE; }   /* Ctrl+C · 창 닫기: 지우고 원래대로 끝남 */
#endif
static void pbName(char *out, int n) {   /* 공유기 목록에 보일 이름 = JawBreaker:<project.jbs 의 name> */
    const char *t = proj_text("project.jbs"), *q = t ? strstr(t, "name") : NULL; char nm[80] = "server";
    if (q) { q = strchr(q, '='); if (q) { q++; while (*q == ' ' || *q == '\t' || *q == '"') q++; int L = 0; while (q[L] && q[L] != '\r' && q[L] != '\n' && q[L] != '"' && L < 79) L++; while (L && q[L - 1] == ' ') L--; if (L) { memcpy(nm, q, (size_t)L); nm[L] = 0; } } }
    snprintf(out, (size_t)n, "JawBreaker:%s", nm); for (char *c = out; *c; c++) if (strchr("<>&\"'", *c)) *c = '_';
}
static void *pbThread(void *a) {
    int slot = (int)(intptr_t)a; PbGw g; char why[200], desc[128], ext[64] = "", pub[64] = ""; int used = 0;
    pthread_mutex_lock(&PBMU); int port = PBM[slot].port, gen = PBM[slot].gen; pthread_mutex_unlock(&PBMU);
    pbName(desc, sizeof desc);
    int ok = pb_find(&g, why, sizeof why) && g.lan[0] && pb_add(&g, "TCP", port, g.lan, desc, 7200, &used, why, sizeof why);
    if (ok) { pb_extip(&g, ext, sizeof ext); pb_stun(PB_STUN, pub, sizeof pub); }
    pthread_mutex_lock(&PBMU);
    int live = PBM[slot].on == 1 && PBM[slot].gen == gen;
    if (ok && live) { PBM[slot].g = g; PBM[slot].on = 2; }
    pthread_mutex_unlock(&PBMU);
    if (ok && !live) { pb_del(&g, "TCP", port); return NULL; }   /* 그 사이 서버를 닫음 */
    if (!ok) { if (!g.lan[0] && !why[0]) snprintf(why, sizeof why, "이 PC 의 주소를 모름"); printf("⚠ PortBreaker — 공유기에 포트 %d 을(를) 열지 못했습니다: %s (같은 네트워크에서는 그대로 됨 · jdh port 로 진단)\n", port, why); fflush(stdout); return NULL; }
    int ek = pb_ip_kind(ext);
    printf("⇄ PortBreaker — 공유기 (%s) 에 포트 %d 을(를) 열었습니다 → %s:%d · 인터넷 주소 ws://%s:%d\n", g.gw, port, g.lan, port, ext[0] ? ext : pub, port);
    if (ek == 2 || pb_ip_kind(pub) == 2) printf("⚠ PortBreaker — 통신사 NAT (100.64.x.x) 라 인터넷에서는 들어올 수 없습니다 (jdh port 로 진단)\n");
    else if (ek == 1) printf("⚠ PortBreaker — 공유기의 바깥 주소 %s 이(가) 사설 주소입니다 (이중 공유기) — 앞쪽 공유기에서도 포워딩해야 합니다\n", ext);
    else if (ext[0] && pub[0] && strcmp(ext, pub)) printf("⚠ PortBreaker — 공유기의 바깥 주소 (%s) 와 공인 주소 (%s) 가 다릅니다 — 공유기 바깥에 또 NAT 가 있어 못 들어올 수 있습니다\n", ext, pub);
    else printf("  들어오는지는 다른 네트워크 (휴대폰 데이터 등) 에서 접속해 확인하십시오\n");
    fflush(stdout);
    for (long t = 0; used; t++) {   /* 임대 2시간 → 50분마다 다시 (영구로 열었으면 그대로) */
        for (int k = 0; k < 3000 * 2; k++) {
            pthread_mutex_lock(&PBMU); int still = PBM[slot].on == 2 && PBM[slot].gen == gen; pthread_mutex_unlock(&PBMU);
            if (!still) return NULL;
#ifdef _WIN32
            Sleep(500);
#else
            usleep(500000);
#endif
        }
        if (!pb_add(&g, "TCP", port, g.lan, desc, 7200, &used, why, sizeof why)) { printf("⚠ PortBreaker — 포트 %d 을(를) 다시 열지 못했습니다: %s\n", port, why); fflush(stdout); }
    }
    return NULL;
}
static void pbOpen(int port) {
    pthread_mutex_lock(&PBMU);
    if (!PBHOOK) { PBHOOK = 1; atexit(pbUnmapAll);
#ifdef _WIN32
        SetConsoleCtrlHandler(pbCtrl, TRUE);
#endif
    }
    int slot = -1; for (int i = 0; i < NPBM; i++) if (!PBM[i].on) { slot = i; break; }
    if (slot >= 0) { PBM[slot].port = port; PBM[slot].on = 1; PBM[slot].gen = ++PBGEN; }
    pthread_mutex_unlock(&PBMU);
    if (slot < 0) return;
    printf("  PortBreaker — 공유기에 포트 %d 을(를) 여는 중…\n", port); fflush(stdout);
    pthread_t th; if (pthread_create(&th, NULL, pbThread, (void *)(intptr_t)slot) == 0) pthread_detach(th); else { pthread_mutex_lock(&PBMU); PBM[slot].on = 0; pthread_mutex_unlock(&PBMU); }
}
static void pbClose(int port) {   /* 서버를 닫음 (zer.disconnect) → 그 포트를 지움 */
    pthread_mutex_lock(&PBMU);
    for (int i = 0; i < NPBM; i++) if (PBM[i].on && PBM[i].port == port) { if (PBM[i].on == 2) pb_del(&PBM[i].g, "TCP", port); PBM[i].on = 0; }
    pthread_mutex_unlock(&PBMU);
}
#endif
/* 같은 네트워크의 다른 기기 (휴대폰 등) 가 쓸 이 PC 의 주소 — 바깥으로 UDP 를 "연결" 만 해 보고 고른 주소 (보내지는 않음) */
static void lanAddr(char *out, int n) {
    snprintf(out, n, "이 PC 의 주소");
#ifdef JB_WASM
    return;   /* wasm 판에는 서버가 없음 */
#else
#ifdef _WIN32
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0); if (s == INVALID_SOCKET) return;
#else
    int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return;
#endif
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(80); a.sin_addr.s_addr = htonl(0x08080808);
    if (connect(s, (struct sockaddr *)&a, sizeof a) == 0) {
        struct sockaddr_in m;
#ifdef _WIN32
        int ml = sizeof m;
#else
        socklen_t ml = sizeof m;
#endif
        if (getsockname(s, (struct sockaddr *)&m, &ml) == 0 && m.sin_addr.s_addr) { unsigned char *b = (unsigned char *)&m.sin_addr.s_addr; snprintf(out, n, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]); }
    }
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
#endif
}
static Peer *hostOf(const char *nm, Node *c) { Peer *P = peerFind(nm); if (!P || P->kind != 3) RT(c, "'%s' 서버가 없습니다 — 먼저 zer.host(\"%s\", 포트) 로 여십시오", nm, nm); hostPump(P); return P; }

/* 문장 — 처리했으면 1 (*st 에 S_OK 등) */
static int ciEqN(const char *a, const char *b, size_t n) { for (size_t i = 0; i < n; i++) { char x = a[i], y = b[i]; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 1; if (!x) return 0; } return 0; }   /* 0 = 같음 (대소문자 무시) */
static int ciEq(const char *a, const char *b) { return strlen(a) == strlen(b) && !ciEqN(a, b, strlen(a)); }
/* 받은 HTTP 머리 글자 ("이름: 값\n…" · m[4][3]) 에서 — 이름은 대소문자 무시 · 같은 이름이 여러 줄이면 ", " 로 이음 (Cookie 는 "; ") */
static char *headerOf(const char *h, const char *name) {
    size_t nl = strlen(name), cap = 64, len = 0; char *out = jb_alloc(cap); out[0] = 0; int cookie = ciEq(name, "cookie");
    for (const char *p = h; *p; ) {
        const char *e = strchr(p, '\n'); size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln > nl && p[nl] == ':' && !ciEqN(p, name, nl)) {
            const char *v = p + nl + 1; size_t vl = ln - nl - 1;
            while (vl && (*v == ' ' || *v == '\t')) { v++; vl--; }
            while (vl && (v[vl - 1] == '\r' || v[vl - 1] == ' ' || v[vl - 1] == '\t')) vl--;
            const char *sep = len ? (cookie ? "; " : ", ") : ""; size_t need = len + strlen(sep) + vl + 1;
            if (need > cap) { cap = need * 2; out = jb_realloc(out, cap); }
            len += (size_t)sprintf(out + len, "%s", sep); memcpy(out + len, v, vl); len += vl; out[len] = 0;
        }
        p = e ? e + 1 : p + ln;
    }
    return out;
}
static char *cookieOf(const char *h, const char *name) {   /* Cookie: a=1; b=2 → 그 이름의 값 (없으면 "") */
    char *all = headerOf(h, "cookie"), *r = jb_strdup(""); size_t nl = strlen(name);
    for (char *p = all; *p; ) {
        while (*p == ' ' || *p == ';') p++;
        char *e = strchr(p, ';'); size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln > nl && p[nl] == '=' && !strncmp(p, name, nl)) { free(r); r = jb_alloc(ln - nl); memcpy(r, p + nl + 1, ln - nl - 1); r[ln - nl - 1] = 0; size_t rl = strlen(r); while (rl && r[rl - 1] == ' ') r[--rl] = 0; break; }
        p = e ? e + 1 : p + ln;
    }
    free(all); return r;
}
static int hdrHas(const char *h, const char *name) {   /* 머리 글자에 그 이름의 줄이 있는지 */
    size_t nl = strlen(name);
    for (const char *p = h; *p; ) { const char *e = strchr(p, '\n'); size_t ln = e ? (size_t)(e - p) : strlen(p); if (ln > nl && p[nl] == ':' && !ciEqN(p, name, nl)) return 1; p = e ? e + 1 : p + ln; }
    return 0;
}
/* 요청 req 에 답함 (zer.reply · replyErr · respond · handle 의 돌려준 값) — 이미 답했거나 끊겼으면 아무것도 안 함 · v 는 놓지 않음 */
static void peerReply(Peer *P, int req, const char *n, int isResp, int status, Value v) {
    for (int k = 0; k < P->npend; k++) if (P->pend[k].req == req && P->pend[k].ws < 0) {   /* HTTP: 글자는 그대로 (text/plain) · 그 밖은 JSON · CORS 머리는 엔진이 정책 (zer.cors · 기본 *) 대로 붙임 */
        char *body = v.k == V_STR ? jb_strdup(v.u.s) : json_of(v), *uh = P->pend[k].hdr;
        char *hd = uh && hdrHas(uh, "content-type") ? jb_strdup(uh) : jb_fmt("Content-Type: %s; charset=utf-8\n%s", v.k == V_STR ? "text/plain" : "application/json", uh ? uh : "");   /* zer.setHeader 로 Content-Type 을 정했으면 그것 */
        jdh_req_respond(-P->pend[k].ws, status, hd, body, (int)strlen(body)); free(hd); free(body); free(uh);
        P->pend[k] = P->pend[--P->npend]; return;
    }
    if (isResp) n = status < 400 ? "reply" : "replyErr";   /* WebSocket 의 ask 에 respond 를 쓰면 상태로 갈라 */
    for (int k = 0; k < P->npend; k++) if (P->pend[k].req == req) {   /* 이미 답했거나 연결이 끊겼으면 아무것도 하지 않음 */
        char *m;
        if (!strcmp(n, "reply")) { char *j = json_of(v); m = jb_fmt("{\"t\":\"ret\",\"id\":%s,\"v\":%s}", P->pend[k].id, j); free(j); }
        else { char *t = v.k == V_STR ? jb_strdup(v.u.s) : fmt_any(v), *j = json_of(v_str(t)); m = jb_fmt("{\"t\":\"err\",\"id\":%s,\"msg\":%s}", P->pend[k].id, j); free(t); free(j); }
        hostSend(P, P->pend[k].ws, m); free(m); free(P->pend[k].id); P->pend[k] = P->pend[--P->npend]; break;
    }
}
/* 키에 맞는 받은 것 하나를 꺼냄 (receiveFor · handle) — 없으면 0 · 서버가 닫혔거나 끊겼으면 오류 */
static int peerTake(Peer *P, char **keys, int nk, Value *out, Node *c, const char *nm, int quiet) {   /* quiet: 닫혔거나 끊겨도 오류 없이 0 (handle — 다시 열거나 reconnect 하면 이어서 받음) */
        if (P->kind == 3) {
    for (int i = 0; i < P->nhq; i++) {
        List *L = P->hq[i].u.l; const char *kd = L->items[0].u.s, *nm2 = L->items[2].u.s; int hit = 0;
        for (int q = 0; q < nk && !hit; q++) { size_t kl = strlen(keys[q]); hit = !strcmp(kd, keys[q]) || !strcmp(nm2, keys[q]) || (!strcmp(kd, "http") && !strncmp(nm2, keys[q], kl) && (nm2[kl] == '?' || nm2[kl] == 0)); }
        if (!hit) continue;
        Value l = hqTake(P, i);
        *out = l; return 1;
    }
    if (P->srv <= 0 && !quiet) RT(c, "서버 '%s' 이(가) 닫혔습니다", nm);
    } else {
    for (int i = 0; i < P->nq; i++) { int hit = 0; for (int q = 0; q < nk && !hit; q++) hit = !strcmp(P->q[i].name, keys[q]); if (!hit) continue;
        PEv e = P->q[i]; memmove(P->q + i, P->q + i + 1, sizeof(PEv) * (P->nq - i - 1)); P->nq--;
        Value l = v_list(1); list_push(l.u.l, v_str(e.name)); list_push(l.u.l, e.v); free(e.name);
        *out = l; return 1;
    }
    if (P->st == 2 && !quiet) RT(c, "백엔드 '%s' 와의 연결이 끊어졌습니다", nm);
    }
    return 0;
}
/* zer.handle — 키에 맞는 것을 받을 때마다 함수를 부르는 실행 하나 (receiveFor 반복을 엔진이 대신) */
typedef struct { char *nm; char **keys; int nk; int fi; Node *c; Env *env; const char *self; } HArg;
static void handleThread(void *ud) {
    HArg h = *(HArg *)ud; free(ud); C.selfNow = h.self;
    int wantRet = JB_SIGS[JB_FNS[h.fi].sig - TY_FN].ret == TY_STRING;
    for (;;) {
        Peer *P = peerFind(h.nm); Value m;
        if (!P) { int r = sleepTick(h.env, h.c); if (r != S_OK) return; continue; }   /* 닫혀 없어졌으면 다시 열릴 때까지 */
        peerPump(P);
        if (peerTake(P, h.keys, h.nk, &m, h.c, h.nm, 1)) {
            int req = P->kind == 3 && m.u.l->n >= 5 ? (int)m.u.l->items[4].u.n : 0;
            Value out = v_num(0);
            int r = rt_fn_invoke(h.fi, h.c, &m, 1, h.env, wantRet ? &out : NULL);   /* m 은 매개변수가 가져감 */
            if (wantRet) {   /* 돌려준 글자 = 답 (HTTP 200 · ask 의 reply) — 요청이 아니면 (알림 · open 등) 버림 */
                if (req > 0) { Peer *Q = peerFind(h.nm); if (Q && Q->kind == 3) peerReply(Q, req, "reply", 0, 200, out); }
                v_free(&out);
            }
            if (C.sig == S_DEAD || C.sig == S_SEND) return;
            if (r != S_OK) return;
            continue;
        }
        int r = sleepTick(h.env, h.c); if (r != S_OK) return;
    }
}
int peer_stmt(Node *c, Env *env, int *st) {
    const char *n = c->name; *st = S_OK;
    if (!strcmp(n, "connect")) {
        char *nm = evs(c->args.v[0], env), *url = evs(c->args.v[1], env);
        if (strncmp(url, "ws://", 5) && strncmp(url, "wss://", 6)) RT(c->args.v[1], "connect 의 주소는 ws:// 나 wss:// 로 시작합니다 (받은 값: \"%s\")", url);
        Peer *P = peerNew(nm, 1); P->ws = jdh_ws_open(url); P->st = P->ws ? 0 : 2; P->url = jb_strdup(url);
        rt_sys("⇄ %s → %s", nm, url); free(nm); free(url); return 1;
    }
    if (!strcmp(n, "handle")) {   /* zer.handle("이름", "키" · [키, …], 함수) — 키에 맞는 것을 받을 때마다 함수(m) · 함수가 글자를 돌려주면 그것으로 답함 */
        char *nm = evs(c->args.v[0], env); peerOf(nm, c);
        Value kv = ev(c->args.v[1], env), fv = ev(c->args.v[2], env); int nk = kv.k == V_LIST ? kv.u.l->n : 1;
        if (!nk) RT(c->args.v[1], "zer.handle 의 키가 비었습니다 (예: \"GET /api/score\" · \"chat\" · [\"open\", \"close\"])");
        HArg *h = jb_calloc(sizeof *h); h->nm = nm; h->nk = nk; h->keys = jb_alloc(sizeof(char *) * nk); h->fi = (int)fv.u.n; fn_retain(h->fi);   /* 클로저면 붙잡아 둠 (라우트는 서버가 끝날 때까지) */ h->c = c; h->self = C.selfNow;
        for (int q = 0; q < nk; q++) { Value x = kv.k == V_LIST ? kv.u.l->items[q] : kv; h->keys[q] = x.k == V_STR ? jb_strdup(x.u.s) : fmt_any(x); }
        v_free(&kv);
        Env *root = env; while (root->p) root = root->p;
        h->env = env_new(root); env_add_run(root, h->env); h->env->dc = jb_calloc(sizeof(Dc));
        rt_spawn_now(handleThread, h);
        return 1;
    }
    if (!strcmp(n, "reconnect")) {   /* zer.reconnect("이름") — 같은 주소로 다시 (끊겼든 아니든 · 기다리지 않음 · 받지 않은 알림은 버림) */
        char *nm = evs(c->args.v[0], env); Peer *O = peerFind(nm);
        const char *u0 = O && O->kind == 1 ? O->url : !O ? lastGet(nm) : NULL;
        if (!u0) RT(c, "'%s' 은(는) zer.connect 로 연 연결이 아닙니다 — 처음에는 zer.connect(\"%s\", \"ws://…\") 로 접속하십시오", nm, nm);
        char *url = jb_strdup(u0);
        Peer *P = peerNew(nm, 1); P->ws = jdh_ws_open(url); P->st = P->ws ? 0 : 2; P->url = url;
        rt_sys("⇄ %s → %s (다시)", nm, url); free(nm); return 1;
    }
    if (!strcmp(n, "spawn")) {   /* zer.spawn("이름", "명령", ["인자", …]) — 표준 입출력으로 (EXE 만) */
#ifdef JB_WASM   /* HTML · APK: 웹 판과 같은 문구 */
        RT(c, "zer.spawn (프로그램 띄우기) 은 EXE 에서만 됩니다 — 웹에서는 zer.connect 로 따로 띄운 백엔드에 접속하십시오");
#endif
        char *nm = evs(c->args.v[0], env), *cmd = evs(c->args.v[1], env); Value a = ev(c->args.v[2], env);
        int na = a.k == V_LIST ? a.u.l->n : 1; char **av = jb_alloc(sizeof(char*) * (na + 2)); av[0] = cmd;
        for (int i = 0; i < na; i++) { Value x = a.k == V_LIST ? a.u.l->items[i] : a; av[i + 1] = x.k == V_STR ? jb_strdup(x.u.s) : fmt_any(x); }
        av[na + 1] = NULL;
        Peer *P = peerNew(nm, 2); int ok = 0;
#ifdef _WIN32
        SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE }; HANDLE inR, inW, outR, outW;
        if (CreatePipe(&inR, &inW, &sa, 0) && CreatePipe(&outR, &outW, &sa, 0)) {
            SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0); SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);
            char *line = jb_strdup("");   /* 명령 줄: 인자마다 따옴표 (안의 " 는 \") */
            for (int i = 0; av[i]; i++) { char *q = jb_fmt("%s%s\"", line, i ? " " : ""); free(line); line = q; for (const char *r = av[i]; *r; r++) { q = jb_fmt("%s%s%c", line, *r == '"' ? "\\" : "", *r); free(line); line = q; } q = jb_fmt("%s\"", line); free(line); line = q; }
            int wl = MultiByteToWideChar(CP_UTF8, 0, line, -1, NULL, 0); wchar_t *wline = jb_alloc(sizeof(wchar_t) * wl); MultiByteToWideChar(CP_UTF8, 0, line, -1, wline, wl);
            STARTUPINFOW si; ZeroMemory(&si, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdInput = inR; si.hStdOutput = outW; si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
            PROCESS_INFORMATION pi;
            if (CreateProcessW(NULL, wline, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); P->proc = pi.hProcess; P->in = inW; P->out = outR; ok = 1; }
            CloseHandle(inR); CloseHandle(outW); if (!ok) { CloseHandle(inW); CloseHandle(outR); }
            free(line); free(wline);
        }
#elif !defined(JB_WASM)
        int pin[2], pout[2];
        if (!pipe(pin) && !pipe(pout)) {
            pid_t pid = fork();
            if (pid == 0) { dup2(pin[0], 0); dup2(pout[1], 1); close(pin[1]); close(pout[0]); execvp(av[0], av); _exit(127); }
            if (pid > 0) { close(pin[0]); close(pout[1]); P->pid = pid; P->in = pin[1]; P->out = pout[0]; ok = 1; signal(SIGPIPE, SIG_IGN); }
        }
#endif
        if (!ok) { P->st = 2; RT(c, "프로그램을 띄우지 못했습니다: %s", cmd); }
        P->st = 1; pthread_t th; pthread_create(&th, NULL, readerThread, P); pthread_detach(th);
        rt_sys("⇄ %s → %s", nm, cmd);
        v_free(&a); free(nm); return 1;
    }
#ifdef JB_WASM
    if (!strcmp(n, "host") || !strcmp(n, "hostTls") || !strcmp(n, "start")) RT(c, "zer.host (서버 열기) 은 EXE 에서만 됩니다 — 서버 프로젝트는 server.bat (jdh run) 으로 띄우고, 여기서는 zer.connect 로 접속하십시오");
    if (!strcmp(n, "every") || !strcmp(n, "after") || !strcmp(n, "stopTimer") || !strcmp(n, "serve") || !strcmp(n, "cors") || !strcmp(n, "setHeader")) RT(c, "zer.%s (서버) 은 EXE 에서만 됩니다 — 서버 프로젝트는 server.bat (jdh run) 으로 띄우십시오", n);
#endif
    if (!strcmp(n, "host") || !strcmp(n, "hostTls") || !strcmp(n, "start")) {   /* zer.host("이름", 포트) · zer.hostTls("이름", 포트, "인증서.pfx", "비밀번호") 또는 ("이름", 포트, "fullchain.pem", "privkey.pem") · zer.start("이름") = serverSettings.json 대로 — 모든 주소로 (같은 네트워크의 휴대폰 등도 · 방화벽이 물을 수 있음) */
        SrvSet S; srvSettings(&S, c);
        int st = !strcmp(n, "start"), tls = !strcmp(n, "hostTls") || (st && S.pfx);
        char *nm = evs(c->args.v[0], env); int port = st ? S.port : (int)evn(c->args.v[1], env);
        if (port < 1 || port > 65535) RT(st ? c : c->args.v[1], "포트는 1 ~ 65535 입니다 (받은 값: %d)", port);
        char *pfx = st ? (S.pfx ? jb_strdup(S.pfx) : NULL) : tls ? evs(c->args.v[2], env) : NULL, *pw = st ? jb_strdup(S.pw ? S.pw : "") : tls ? evs(c->args.v[3], env) : NULL;
        int fl = S.local ? 1 /* JDH_SRV_LOCAL */ : 0;
        Peer *P = peerNew(nm, 3); P->port = port; P->tls = tls; P->srv = tls ? jdh_srv_listen_tls(port, fl, pfx, pw) : jdh_srv_listen(port, fl);
        if (P->srv <= 0) {
            P->st = 2;
            if (tls) {
#if !defined(_WIN32) && !defined(JB_WASM)
                if (jb_tls_error()) RT(c, "보안 서버 (포트 %d) 를 열지 못했습니다 — %s", port, jb_tls_error());
#endif
#ifndef JB_WASM
                if (jdh_tls_why()) RT(c, "보안 서버 (포트 %d) 를 열지 못했습니다 — %s · 인증서 '%s'", port, jdh_tls_why(), pfx);
#endif
                RT(c, "보안 서버 (포트 %d) 를 열지 못했습니다 — 인증서 '%s' 이(가) 없거나, 비밀번호 (.pfx) · 개인 키 파일 (PEM) 이 틀렸거나 짝이 맞지 않거나, 포트를 쓰는 중입니다", port, pfx);
            }
            RT(c, "포트 %d 을(를) 열지 못했습니다 (다른 프로그램이 쓰는 중이거나 막힘)", port);
        }
        P->st = 1; char ip[64]; lanAddr(ip, sizeof ip); const char *ws = tls ? "wss" : "ws", *ht = tls ? "https" : "http";
        if (S.found) {   /* serverSettings.json 의 지키기 (zer.limit 로 나중에 바꿀 수 있음) */
            if (S.maxPacket || S.perSec) jdh_srv_limit(P->srv, S.maxPacket, S.perSec);
            P->maxClients = S.maxClients; P->maxPacket = S.maxPacket; P->perSec = S.perSec;
            printf("⇄ serverSettings.json — maxPacket %d · perSec %d · maxClients %d%s\n", S.maxPacket, S.perSec, S.maxClients, S.local ? " · 이 PC 만 (127.0.0.1)" : ""); fflush(stdout);
        }
#ifndef JB_WASM
        if (S.upnp) { if (S.local) { printf("⚠ PortBreaker — serverSettings.json 의 host 가 이 PC 만 (127.0.0.1) 이라 공유기 포트를 열지 않습니다\n"); fflush(stdout); } else pbOpen(port); }
#endif
        free(S.pfx); free(S.pw); P->t0 = pmsNow(); bansLoad();
        if (S.local) snprintf(ip, sizeof ip, "127.0.0.1");
        /* 주소는 늘 찍음 (server.bat 창에서 보고 게임의 zer.connect 에 씀) */
        printf("⇄ %s서버 '%s' 열림 — 이 PC: %s://127.0.0.1:%d · 같은 네트워크 (휴대폰 등): %s://%s:%d · HTTP: %s://%s:%d/\n  게임에서: zer.connect(\"%s\", \"위 주소\");   %s\n",
            tls ? "보안 " : "", nm, ws, port, ws, ip, port, ht, ip, port, nm,
#ifdef _WIN32
            "(처음이면 Windows 방화벽이 물을 수 있음 — 허용)"
#else
            S.local ? "" : "(다른 PC 에서 안 되면 방화벽: jdh port firewall 포트)"
#endif
            ); fflush(stdout);
        consoleStart(); free(pfx); free(pw); free(nm); return 1;
    }
    if (!strcmp(n, "setId")) {   /* zer.setId("srv", 연결번호, "id") — 그 연결에 이름을 붙임 (/list · /kick id · /banid) · 밴된 id 면 바로 끊음 */
        char *nm = evs(c->args.v[0], env); Peer *P = hostOf(nm, c); int w = (int)evn(c->args.v[1], env); char *id = evs(c->args.v[2], env);
        for (int i = 0; i < P->nconns; i++) if (P->conns[i] == w) {
            cidDrop(w); if (*id) { NCIDS++; CIDS = jb_realloc(CIDS, sizeof(struct CId) * NCIDS); CIDS[NCIDS - 1].ws = w; CIDS[NCIDS - 1].id = jb_strdup(id); }
            if (idBanned(id)) { hostDrop(P, i, "id 밴"); P->blockedN++; }
            break;
        }
        free(id); free(nm); return 1;
    }
    if (!strcmp(n, "kick") || !strcmp(n, "banIp") || !strcmp(n, "banId") || !strcmp(n, "unban")) {   /* zer.kick("srv", 연결번호) · banIp("srv", "IP" 또는 연결번호) · banId("srv", "id" 또는 연결번호) · unban("srv", "IP 또는 id") */
        char *nm = evs(c->args.v[0], env); Peer *P = hostOf(nm, c); Value v = ev(c->args.v[1], env);
        char *who = v.k == V_STR ? jb_strdup(v.u.s) : jb_fmt("%d", (int)(v.k == V_NUM ? v.u.n : 0)); v_free(&v);
        char *msg = banDo(P, n[0] == 'k' ? 'k' : n[0] == 'u' ? 'u' : n[4] == 'p' ? 'i' : 'd', who);
        free(who); free(nm);
        if (msg) { if (n[0] == 'k' || n[0] == 'u') free(msg); else { char *m2 = jb_strdup(msg + 4); free(msg); RT(c->args.v[1], "%s", m2); } }   /* 강퇴 · 풀기: 없으면 조용히 */
        return 1;
    }
    if (!strcmp(n, "limit")) {   /* zer.limit("이름", 최대 바이트, 초당 접속) — 디도스 막기 (jdh_srv_limit · 0 = 기본 / 제한 없음) */
        char *nm = evs(c->args.v[0], env); Peer *P = hostOf(nm, c);
        int mb = (int)evn(c->args.v[1], env), ps = (int)evn(c->args.v[2], env);
        if (mb < 0 || ps < 0) RT(c, "limit 의 값은 0 이상입니다 (0 = 기본 16MB · 제한 없음)");
        jdh_srv_limit(P->srv, mb, ps); P->maxPacket = mb; P->perSec = ps; free(nm); return 1;
    }
    if (!strcmp(n, "every") || !strcmp(n, "after") || !strcmp(n, "stopTimer")) {   /* zer.every("srv", "tick", 1000) · zer.after("srv", "save", 5000) · zer.stopTimer("srv", "tick") */
        char *nm = evs(c->args.v[0], env); Peer *P = hostOf(nm, c); char *tn = evs(c->args.v[1], env);
        for (int k = 0; k < P->ntm; k++) if (!strcmp(P->tm[k].name, tn)) { free(P->tm[k].name); P->tm[k--] = P->tm[--P->ntm]; }   /* 같은 이름은 바꿈 */
        if (strcmp(n, "stopTimer")) {
            double ms = evn(c->args.v[2], env);
            if (!(ms >= 10)) RT(c->args.v[2], "타이머 간격은 10ms 이상입니다 (받은 값: %g)", ms);
            if (P->ntm >= 256) RT(c, "타이머는 서버마다 256개까지입니다");
            P->tm = jb_realloc(P->tm, sizeof(*P->tm) * (P->ntm + 1));
            P->tm[P->ntm].name = tn; tn = NULL; P->tm[P->ntm].every = (long long)ms; P->tm[P->ntm].next = pmsNow() + (long long)ms; P->tm[P->ntm].repeat = !strcmp(n, "every"); P->ntm++;
        }
        free(tn); free(nm); return 1;
    }
    if (!strcmp(n, "serve")) {   /* zer.serve("이름", "/", "public") — 그 폴더의 파일을 그 경로로 (엔진이 바로 보냄 · 없는 파일은 JB 코드로) */
        char *nm = evs(c->args.v[0], env); Peer *SP = hostOf(nm, c); char *pre = evs(c->args.v[1], env), *dir = evs(c->args.v[2], env);
        if (pre[0] != '/') RT(c->args.v[1], "경로는 / 로 시작합니다 (예: \"/\" · \"/static\") — 받은 값: \"%s\"", pre);
        for (const char *q = pre; *q; q++) if ((unsigned char)*q <= 32 || *q == '?' || *q == '#' || *q == '%' || *q == '\\') RT(c->args.v[1], "경로에 빈칸 · ? · # · %% · \\ 는 쓸 수 없습니다 — 받은 값: \"%s\"", pre);
        { size_t L = strlen(pre); while (L > 1 && pre[L - 1] == '/') pre[--L] = 0; }
        for (char *q = dir; *q; q++) if (*q == '\\') *q = '/';
        char *d0 = dir; while (!strncmp(d0, "./", 2)) d0 += 2;
        { size_t L = strlen(d0); while (L && d0[L - 1] == '/') d0[--L] = 0; }
        if (!*d0 || d0[0] == '/' || strchr(d0, ':') || strstr(d0, "..")) RT(c->args.v[2], "폴더는 프로젝트 안의 경로입니다 (예: \"public\" · \"web/dist\") — 받은 값: \"%s\"", dir);
#ifndef JB_WASM
        char *disk = jb_fmt("%s/%s", projRoot(), d0), full[4096]; struct stat sb; int onDisk = !stat(disk, &sb) && (sb.st_mode & S_IFMT) == S_IFDIR;
#ifdef _WIN32
        if (onDisk && !_fullpath(full, disk, sizeof full)) onDisk = 0;
#else
        if (onDisk && !realpath(disk, full)) onDisk = 0;
#endif
        int nf = 0; const char **rels = NULL; const unsigned char **bufs = NULL; size_t *lens = NULL, dl = strlen(d0);
        if (!onDisk) for (int i = 0; i < P.nfiles; i++) {   /* EXE 에 든 파일: 그 폴더 아래 것 */
            const char *fp = P.files[i].path; if (strncmp(fp, d0, dl) || fp[dl] != '/') continue;
            size_t L = 0; const unsigned char *b = proj_bytes(fp, &L); if (!b) continue;
            rels = jb_realloc(rels, sizeof(char *) * (nf + 1)); bufs = jb_realloc(bufs, sizeof(char *) * (nf + 1)); lens = jb_realloc(lens, sizeof(size_t) * (nf + 1));
            rels[nf] = fp + dl + 1; bufs[nf] = b; lens[nf] = L; nf++;
        }
        if (!onDisk && !nf) RT(c->args.v[2], "폴더 '%s' 이(가) 없거나 비어 있습니다 (프로젝트 안의 폴더 · 예: public/index.html)", d0);
        jdh_srv_serve(SP->srv, pre, onDisk ? full : NULL, nf, rels, bufs, lens);
        if (onDisk) printf("⇄ '%s' 정적 파일: %s → %s/ (디스크 · 고치면 바로)\n", nm, pre, d0); else printf("⇄ '%s' 정적 파일: %s → %s/ (EXE 에 든 파일 %d 개)\n", nm, pre, d0, nf);
        fflush(stdout);
        free(rels); free(bufs); free(lens); free(disk);
#endif
        free(pre); free(dir); free(nm); return 1;
    }
    if (!strcmp(n, "cors")) {   /* zer.cors("이름", "https://a.com https://b.com") — 그 주소의 웹 페이지만 읽게 (쿠키 허용) · "*" = 누구나 (기본) · "" = 끔 (같은 주소만) */
        char *nm = evs(c->args.v[0], env); Peer *P = hostOf(nm, c); char *o = evs(c->args.v[1], env);
        if (strcmp(o, "*")) for (char *p = o; *p; ) {   /* 주소마다: http(s)://호스트[:포트] (경로 · 끝의 / 없음) */
            while (*p == ' ' || *p == ',') p++; if (!*p) break;
            char *e = p; while (*e && *e != ' ' && *e != ',') e++;
            int okp = (!strncmp(p, "http://", 7) || !strncmp(p, "https://", 8)); char *h = p + (p[4] == 's' ? 8 : 7);
            if (okp) { okp = h < e; for (char *q = h; q < e && okp; q++) if (*q == '/' || *q == '*' || (unsigned char)*q < 33) okp = 0; }
            if (!okp) RT(c->args.v[1], "CORS 주소는 \"https://forum.example.com\" 꼴입니다 (경로 · 끝의 / 없이 · 여러 개는 빈칸으로 · 누구나 = \"*\" · 끔 = \"\") — 받은 값: \"%.*s\"", (int)(e - p), p);
            p = e;
        }
        jdh_srv_cors(P->srv, o); free(o); free(nm); return 1;
    }
    if (!strcmp(n, "route")) {   /* zer.route("이름", "GET /api/score") — 받을 HTTP 경로 (정하면 나머지는 404) · receive 의 이름 = 이 글자 */
        char *nm = evs(c->args.v[0], env); Peer *P = hostOf(nm, c); char *rt = evs(c->args.v[1], env);
        const char *sp = strchr(rt, ' '), *rp = rt[0] == '/' ? rt : sp ? sp + 1 : rt;
        if (rp[0] != '/') RT(c->args.v[1], "경로는 / 로 시작합니다 (예: \"GET /api/score\" · \"/api/*\") — 받은 값: \"%s\"", rt);
        P->routes = jb_realloc(P->routes, sizeof(char *) * (P->nroutes + 1)); P->routes[P->nroutes++] = rt; free(nm); return 1;
    }
    if (!strcmp(n, "get") || !strcmp(n, "request")) {   /* 웹 API: zer.get("주소") as ("v") · zer.request(방법, 주소, 본문, 머리) as ("v") — 30초 · string = 본문 · int = 상태 · compound = [상태, 본문 (JSON 이면 값)] */
        rt_need_async(c);
        int g = !strcmp(n, "get");
        char *meth = g ? jb_strdup("GET") : evs(c->args.v[0], env), *url = evs(c->args.v[g ? 0 : 1], env), *body = NULL, *hd = NULL; int json = 0;
        if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) RT(c->args.v[g ? 0 : 1], "주소는 http:// 나 https:// 로 시작합니다 (받은 값: \"%s\")", url);
        if (!g) {
            Value b = ev(c->args.v[2], env); body = b.k == V_STR ? jb_strdup(b.u.s) : json_of(b); json = b.k != V_STR; v_free(&b);
            hd = evs(c->args.v[3], env);
            if (json && !strstr(hd, "ontent-") ) { char *h2 = jb_fmt("%s%sContent-Type: application/json", hd, *hd ? "\n" : ""); free(hd); hd = h2; }
        }
        int id = jdh_http_request(meth, url, hd && *hd ? hd : NULL, body, body ? (int)strlen(body) : 0);
        if (!id) RT(c, "요청을 시작하지 못했습니다 (동시에 64개까지): %s", url);
        double t0 = perf_now(); int stt;
        while ((stt = jdh_http_status(id)) == -1) {
            if (perf_now() - t0 > 30000) { jdh_http_close(id); RT(c, "30초 안에 답이 오지 않았습니다: %s", url); }
            int r = sleepTick(env, c); if (r != S_OK) { jdh_http_close(id); *st = r; return 1; }
        }
        if (stt == 0) { jdh_http_close(id); RT(c, "접속하지 못했습니다: %s", url); }
        int bn = jdh_http_size(id); char *rb = malloc(bn + 1); int got = bn > 0 ? jdh_http_read(id, 0, rb, bn) : 0; rb[got > 0 ? got : 0] = 0; jdh_http_close(id);
        Value out; int ty = c->asInfo->ty;
        if (ty == TY_STRING) out = v_strown(rb), rb = NULL;
        else if (ty == TY_INT) out = v_num(stt);
        else { Value pv; out = v_list(1); list_push(out.u.l, v_num(stt)); if (jparseP(rb, &pv) > 0) list_push(out.u.l, pv); else list_push(out.u.l, v_str(rb)); }
        Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = out;
        free(rb); free(meth); free(url); free(body); free(hd); return 1;
    }
    if (!strcmp(n, "setHeader")) {   /* zer.setHeader("이름", 요청번호, "머리 이름", "값") — 그 HTTP 요청의 답 (reply · respond) 에 붙일 머리 · 여러 번 = 여러 줄 (Set-Cookie 등) */
        char *nm = evs(c->args.v[0], env); Peer *P = hostOf(nm, c); int req = (int)evn(c->args.v[1], env);
        if (req < 1 || req > P->seq) RT(c->args.v[1], "요청 번호 %d 은(는) 받은 적이 없습니다 (zer.receive 로 받은 [종류, 연결, 이름, 값, 요청번호] 의 다섯째)", req);
        char *hn = evs(c->args.v[2], env), *hv = evs(c->args.v[3], env);
        if (!*hn) RT(c->args.v[2], "머리 이름이 비었습니다 (예: \"Set-Cookie\" · \"Location\" · \"Cache-Control\")");
        for (const char *q = hn; *q; q++) if (!strchr("!#$%&'*+-.^_`|~", *q) && !((*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z'))) RT(c->args.v[2], "머리 이름 '%s' 에 쓸 수 없는 글자가 있습니다 (영문 · 숫자 · - 등 · 빈칸과 : 는 안 됨)", hn);
        if (ciEq(hn, "Content-Length") || ciEq(hn, "Connection") || ciEq(hn, "Transfer-Encoding")) RT(c->args.v[2], "'%s' 머리는 엔진이 정합니다 — 직접 넣을 수 없습니다", hn);
        for (const unsigned char *q = (const unsigned char *)hv; *q; q++) if ((*q < 32 && *q != '\t') || *q == 127) RT(c->args.v[3], "머리 '%s' 의 값에 줄바꿈이나 제어 문자를 넣을 수 없습니다 (머리 끼워 넣기 공격을 막음)", hn);
        int found = 0;
        for (int k = 0; k < P->npend; k++) if (P->pend[k].req == req) {
            if (P->pend[k].ws >= 0) RT(c->args.v[1], "요청 번호 %d 은(는) WebSocket 의 ask 입니다 — setHeader 는 HTTP 요청 (m[1] == \"http\") 에만 씁니다", req);
            char *o = P->pend[k].hdr; P->pend[k].hdr = jb_fmt("%s%s: %s\n", o ? o : "", hn, hv); free(o);
            if (strlen(P->pend[k].hdr) > 16384) RT(c, "한 답의 머리가 너무 깁니다 (16KB 까지)");
            found = 1; break;
        }
        (void)found;   /* 이미 답했거나 끊긴 요청이면 아무것도 하지 않음 (reply 와 같게) */
        free(hn); free(hv); free(nm); return 1;
    }
    if (!strcmp(n, "reply") || !strcmp(n, "replyErr") || !strcmp(n, "respond")) {   /* zer.reply("이름", 요청번호, 값) · zer.replyErr("이름", 요청번호, "메시지") · zer.respond("이름", 요청번호, 상태, 값) (HTTP) */
        char *nm = evs(c->args.v[0], env); Peer *P = hostOf(nm, c); int req = (int)evn(c->args.v[1], env);
        if (req < 1 || req > P->seq) RT(c->args.v[1], "요청 번호 %d 은(는) 받은 적이 없습니다 (zer.receive 로 받은 [종류, 연결, 이름, 값, 요청번호] 의 다섯째)", req);
        int isResp = !strcmp(n, "respond"), status = isResp ? (int)evn(c->args.v[2], env) : !strcmp(n, "reply") ? 200 : 500;
        if (isResp && (status < 100 || status > 599)) RT(c->args.v[2], "HTTP 상태는 100 ~ 599 입니다 (받은 값: %d)", status);
        Value v = ev(c->args.v[isResp ? 3 : 2], env);
        peerReply(P, req, n, isResp, status, v);
        v_free(&v); free(nm); return 1;
    }
    if (!strcmp(n, "emitTo")) {   /* zer.emitTo("이름", 연결번호, "알림", 값) — 한 클라이언트에만 (끊겼으면 무시) */
        char *nm = evs(c->args.v[0], env); Peer *P = hostOf(nm, c); int w = (int)evn(c->args.v[1], env);
        char *en = evs(c->args.v[2], env); Value v = ev(c->args.v[3], env); char *j = json_of(v), *ej = json_of(v_str(en));
        char *m = jb_fmt("{\"t\":\"ev\",\"name\":%s,\"v\":%s}", ej, j);
        for (int k = 0; k < P->nconns; k++) if (P->conns[k] == w) hostSend(P, w, m);
        free(m); free(j); free(ej); free(en); v_free(&v); free(nm); return 1;
    }
    if (!strcmp(n, "emit")) {
        char *nm = evs(c->args.v[0], env), *en = evs(c->args.v[1], env); Peer *P = peerOf(nm, c); peerPump(P);
        if (P->st != 1) RT(c, "백엔드 '%s' 에 아직 연결되지 않았습니다 (zer.peerOn 으로 확인)", nm);
        Value v = ev(c->args.v[2], env); char *j = json_of(v), *ej = json_of(v_str(en));
        char *m = jb_fmt("{\"t\":\"ev\",\"name\":%s,\"v\":%s}", ej, j);
        if (P->kind == 3) for (int k = 0; k < P->nconns; k++) hostSend(P, P->conns[k], m);   /* 서버: 모든 클라이언트에 */
        else peerSend(P, m);
        free(m); free(j); free(ej); v_free(&v); free(nm); free(en); return 1;
    }
    if (!strcmp(n, "ask")) {
        rt_need_async(c);
        char *nm = evs(c->args.v[0], env), *fn = evs(c->args.v[1], env); Peer *P = peerOf(nm, c);
        if (P->kind == 3) RT(c, "'%s' 은(는) 이 프로그램이 연 서버라 ask 를 쓸 수 없습니다 — 클라이언트의 ask 는 zer.receive 로 받아 zer.reply 로 답합니다", nm);
        Value a = ev(c->args.v[2], env); char *aj = json_of(a), *fj = json_of(v_str(fn));
        double t0 = perf_now();
        for (peerPump(P); P->st == 0 && perf_now() - t0 < 10000; peerPump(P)) { int r = sleepTick(env, c); if (r != S_OK) { *st = r; return 1; } }
        if (P->st != 1) RT(c, "백엔드 '%s' 에 연결하지 못했습니다", nm);
        int id = ++P->seq;
        P->rets = jb_realloc(P->rets, sizeof(PRet) * (P->nrets + 1)); memset(&P->rets[P->nrets], 0, sizeof(PRet)); P->rets[P->nrets].id = id; int ri = P->nrets++;
        char *m = jb_fmt("{\"t\":\"call\",\"id\":%d,\"fn\":%s,\"args\":%s%s%s}", id, fj, a.k == V_LIST ? "" : "[", aj, a.k == V_LIST ? "" : "]"); peerSend(P, m); free(m);
        for (;;) {
            peerPump(P);
            if (P->rets[ri].done) break;
            if (P->st == 2) RT(c, "백엔드 '%s' 와의 연결이 끊어졌습니다", nm);
            if (perf_now() - t0 > 10000) RT(c, "백엔드 '%s' 이(가) 10초 안에 답하지 않았습니다 (%s)", nm, fn);
            int r = sleepTick(env, c); if (r != S_OK) { *st = r; return 1; }
        }
        PRet R = P->rets[ri]; P->rets[ri] = P->rets[--P->nrets];
        if (R.isErr) RT(c, "백엔드 '%s': %s", nm, R.msg);
        Value got = peerVal(R.v, c->asInfo, c);
        Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = got;
        v_free(&a); free(aj); free(fj); free(nm); free(fn); return 1;
    }
    if (!strcmp(n, "receiveFor")) {   /* zer.receiveFor("이름", "키") as ("m") — 키에 맞는 것만 (서버: 종류 · 이름 · HTTP 경로 / 클라이언트: 알림 이름) · 여러 파일이 나눠 받음 */
        rt_need_async(c);
        char *nm = evs(c->args.v[0], env); Peer *P = peerOf(nm, c);
        Value kv = ev(c->args.v[1], env); int nk = kv.k == V_LIST ? kv.u.l->n : 1; char **keys = jb_alloc(sizeof(char *) * (nk ? nk : 1));   /* 키 하나 또는 [키, …] */
        for (int q = 0; q < nk; q++) { Value x = kv.k == V_LIST ? kv.u.l->items[q] : kv; keys[q] = x.k == V_STR ? jb_strdup(x.u.s) : fmt_any(x); }
        v_free(&kv); char *key = jb_strdup(nk ? keys[0] : "");
#define KEYS_FREE() do { for (int q = 0; q < nk; q++) free(keys[q]); free(keys); } while (0)
        for (;;) {
            peerPump(P);
            Value got; if (peerTake(P, keys, nk, &got, c, nm, 0)) { Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = got; free(nm); free(key); KEYS_FREE(); return 1; }
            int r = sleepTick(env, c); if (r != S_OK) { *st = r; return 1; }
        }
    }
    if (!strcmp(n, "receive")) {
        rt_need_async(c);
        char *nm = evs(c->args.v[0], env); Peer *P = peerOf(nm, c);
        if (P->kind == 3) {   /* 서버: [종류, 연결번호, 이름, 값, 요청번호] */
            for (;;) { hostPump(P); if (P->nhq) break; if (P->srv <= 0) RT(c, "서버 '%s' 이(가) 닫혔습니다", nm); int r = sleepTick(env, c); if (r != S_OK) { *st = r; return 1; } }
            Value l = hqTake(P, 0);
            Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = l; free(nm); return 1;
        }
        for (;;) { peerPump(P); if (P->nq) break; if (P->st == 2) RT(c, "백엔드 '%s' 와의 연결이 끊어졌습니다", nm); int r = sleepTick(env, c); if (r != S_OK) { *st = r; return 1; } }
        PEv e = P->q[0]; memmove(P->q, P->q + 1, sizeof(PEv) * (P->nq - 1)); P->nq--;
        Value l = v_list(1); list_push(l.u.l, v_str(e.name)); list_push(l.u.l, e.v); free(e.name);
        Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = l;
        free(nm); return 1;
    }
    if (!strcmp(n, "disconnect")) { char *nm = evs(c->args.v[0], env); peerClose(nm); free(nm); return 1; }
    return 0;
}
/* 식: zer.peerOn("p") · zer.peerMsgs("p") · 서버 데이터 (dis 로 모니터를 그릴 때): zer.clients("srv") · zer.ping("srv"[, 연결번호]) · zer.stats("srv") · zer.conns("srv") */
static Value pair(const char *k, Value v) { Value e = v_list(1); list_push(e.u.l, v_str(k)); list_push(e.u.l, v); return e; }
static int avgPing(Peer *P) { long long s = 0; int n = 0; for (int k = 0; k < P->nconns; k++) { int r = jdh_ws_rtt(P->conns[k]); if (r >= 0) { s += r; n++; } } return n ? (int)(s / n) : -1; }
Value peer_query(Node *e, Env *env) {
    if (!strcmp(e->name, "getHeader") || !strcmp(e->name, "getCookie")) {   /* zer.getHeader(m[4][3], "User-Agent") · zer.getCookie(m[4][3], "sid") — 없으면 "" */
        char *h = evs(e->args.v[0], env), *k = evs(e->args.v[1], env), *r = e->name[3] == 'H' ? headerOf(h, k) : cookieOf(h, k);
        Value v = v_str(r); free(r); free(h); free(k); return v;
    }
    char *nm = evs(e->args.v[0], env); Peer *P = peerFind(nm); free(nm);
    if (P) peerPump(P);
    const char *q = e->name; int srv = P && P->kind == 3 && P->srv > 0;
    if (!strcmp(q, "peerOn")) return v_num(P && P->st == 1 && (P->kind != 3 || P->srv > 0));
    if (!strcmp(q, "peerMsgs")) return v_num(P ? (P->kind == 3 ? P->nhq : P->nq) : 0);
    if (!strcmp(q, "clients")) return v_num(srv ? P->nconns : 0);
    if (!strcmp(q, "ping")) {   /* ms · -1 = 아직 모름 (서버가 2초마다 핑) */
        if (P && P->kind != 3) { if (!P->wantPing) { P->wantPing = 1; peerPump(P); } if (P->kind == 1) return v_num(jdh_ws_rtt(P->ws)); pthread_mutex_lock(&P->mu); int r = P->rtt; pthread_mutex_unlock(&P->mu); return v_num(r); }   /* 클라이언트: 서버까지 (처음 물을 때 재기 시작) */
        if (!srv) return v_num(-1);
        if (e->args.n < 2) return v_num(avgPing(P));
        return v_num(jdh_ws_rtt((int)evn(e->args.v[1], env)));
    }
    if (!strcmp(q, "conns")) {   /* [[연결번호, "보낸 곳", 핑, "id"], …] (id = zer.setId · 없으면 "") */
        Value out = v_list(1); out.u.l->comp = 1;
        if (srv) for (int k = 0; k < P->nconns; k++) { char addr[96] = ""; jdh_req_info(P->conns[k], 3, addr, sizeof addr); Value r = v_list(1); r.u.l->comp = 1; list_push(r.u.l, v_num(P->conns[k])); list_push(r.u.l, v_str(addr)); list_push(r.u.l, v_num(jdh_ws_rtt(P->conns[k]))); { const char *id = cidOf(P->conns[k]); list_push(r.u.l, v_str(id ? id : "")); } list_push(out.u.l, r); }
        return out;
    }
    if (!strcmp(q, "bans")) {   /* [["ip", "1.2.3.4"], ["id", "bob"], …] */
        Value out = v_list(1); out.u.l->comp = 1; bansLoad();
        for (int i = 0; i < NBIP; i++) list_push(out.u.l, pair("ip", v_str(BIP[i]))); for (int i = 0; i < NBID; i++) list_push(out.u.l, pair("id", v_str(BID[i])));
        return out;
    }
    if (!strcmp(q, "idOf")) { const char *id = srv ? cidOf((int)evn(e->args.v[1], env)) : NULL; return v_str(id ? id : ""); }   /* zer.idOf("srv", 연결번호) — setId 로 붙인 이름 (없으면 "") */
    /* stats: [["이름", 값], …] — s["clients"] 처럼 꺼냄 */
    Value out = v_list(1); out.u.l->comp = 1;
    if (srv) {
        list_push(out.u.l, pair("port", v_num(P->port))); list_push(out.u.l, pair("tls", v_num(P->tls))); list_push(out.u.l, pair("tlsReloads", v_num(P->tls ? jdh_srv_tls_reloads(P->srv) : 0)));
        list_push(out.u.l, pair("clients", v_num(P->nconns))); list_push(out.u.l, pair("maxClients", v_num(P->maxClients)));
        list_push(out.u.l, pair("maxPacket", v_num(P->maxPacket > 0 ? P->maxPacket : 16777216))); list_push(out.u.l, pair("perSec", v_num(P->perSec)));
        list_push(out.u.l, pair("ping", v_num(avgPing(P))));
        list_push(out.u.l, pair("received", v_num((double)P->recvN))); list_push(out.u.l, pair("sent", v_num((double)P->sentN)));
        list_push(out.u.l, pair("http", v_num((double)P->httpN))); list_push(out.u.l, pair("static", v_num((double)jdh_srv_static_count(P->srv)))); { int av, p95, sl; char sp[160]; jdh_srv_timing(P->srv, &av, &p95, &sl, sp, sizeof sp); list_push(out.u.l, pair("avgMs", v_num(av))); list_push(out.u.l, pair("p95Ms", v_num(p95))); list_push(out.u.l, pair("slowMs", v_num(sl))); list_push(out.u.l, pair("slowPath", v_str(sp))); } list_push(out.u.l, pair("blocked", v_num((double)P->blockedN)));
        list_push(out.u.l, pair("queued", v_num(P->nhq))); list_push(out.u.l, pair("uptime", v_num((pmsNow() - P->t0) / 1000.0)));
    } else {
        list_push(out.u.l, pair("on", v_num(P && P->st == 1))); list_push(out.u.l, pair("queued", v_num(P ? P->nq : 0)));
    }
    return out;
}
/* Locmitt (locmitt.c) 가 같이 쓰는 것 — 메시지 읽기 · 이 PC 의 같은 네트워크 주소 · 단조 시계 */
char *peer_jfield(const char *s, const char *key) { return jfield(s, key); }
char *peer_jstr(const char *s, const char *key) { return jstr(s, key); }
int peer_jparse(const char *s, Value *v) { return jparseP(s, v); }
void peer_lan_addr(char *out, int n) { lanAddr(out, n); }
long long peer_ms(void) { return pmsNow(); }
