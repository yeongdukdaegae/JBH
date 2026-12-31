/* p1_message.c — 메시지 읽기와 보내기
 * peer.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include "../rt.h"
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
int jdh_ws_open(const char *url);
int jdh_ws_state(int id);
int jdh_ws_send(int id, const void *data, int n, int text);
int jdh_ws_peek(int id);
int jdh_ws_recv(int id, void *buf, int n);
void jdh_ws_close(int id);
int jdh_ws_ping(int id);
int jdh_ws_rtt(int id);
int jdh_srv_listen(int port, int flags);
int jdh_srv_ws(int sid);
int jdh_srv_next(int sid);
void jdh_srv_close(int sid);
int jdh_req_info(int id, int what, char *out, int n);
int jdh_req_respond(int rid, int status, const char *headers, const void *body, int n);
int jdh_req_size(int rid);
int jdh_req_read(int rid, int offset, void *buf, int n);
int jdh_srv_listen_tls(int port, int flags, const char *pfx, const char *password);
int jdh_srv_limit(int sid, int max_bytes, int per_sec);
int jdh_srv_cors(int sid, const char *origins);
long long jdh_srv_static_count(int sid);
int jdh_srv_tls_reloads(int sid);
int jdh_srv_timing(int sid, int *avg, int *p95, int *slow, char *path, int pn);
#if !defined(_WIN32) && !defined(JB_WASM)
const char *jb_tls_error(void);
#endif
#ifndef JB_WASM
const char *jdh_tls_why(void); /* 인증서를 읽지 못한 까닭 (없으면 NULL) */
#endif
extern const unsigned char *proj_bytes(const char *path, size_t *len);
int jdh_srv_serve(int sid, const char *pre, const char *disk, int nf, const char *const *rels,
                  const unsigned char *const *bufs, const size_t *lens);
int jdh_http_request(const char *method, const char *url, const char *headers, const void *body, int n);
int jdh_http_status(int id);
int jdh_http_size(int id);
int jdh_http_read(int id, int offset, void *buf, int n);
void jdh_http_close(int id);

static int32_t i32(double x) {
    if (!isfinite(x)) return 0;
    double t = fmod(trunc(x), 4294967296.0);
    if (t < 0) t += 4294967296.0;
    return (int32_t)(uint32_t)t;
}

typedef struct {
    char *name;
    Value v;
} PEv;

typedef struct {
    int id, done, isErr;
    Value v;
    char *msg;
} PRet;

typedef struct Peer {
    const char *name;
    int kind; /* 1 WebSocket · 2 자식 프로세스 · 3 서버 (zer.host) */
    char *url; /* zer.connect 의 주소 (zer.reconnect 가 씀) */
    char **routes;
    int nroutes; /* zer.route 로 정한 HTTP 경로 (있으면 맞지 않는 요청은 404) */

    struct PTimer {
        char *name;
        long long every, next;
        int repeat;
    } *tm;

    int ntm; /* 서버 타이머 (zer.every · after · stopTimer) → receive 에 ["timer", 0, 이름, 0, 0] */
    /* 서버: 연결 · 받은 것 · 답할 ask */
    int srv, port, tls, maxClients, maxPacket, perSec;
    long long recvN, sentN, httpN, blockedN, t0, lastPing;
    int *conns;
    int nconns;
    Value *hq;
    int *hqn, nhq;
    long long hqb;

    struct HPend {
        int req, ws;
        char *id, *hdr;
    } *pend;

    int npend;
    int ws, st; /* st: 0 여는 중 · 1 열림 · 2 닫힘 */
    int rtt, wantPing;
    long long
        cPing; /* 클라이언트 (connect · spawn) 의 zer.ping: 처음 물은 뒤부터 2초마다 {"t":"ping","v":시각} → {"t":"pong"} 으로 잼 · -1 = 모름 */
    pthread_mutex_t mu;
    char **lines;
    int nlines; /* 프로세스가 보낸 줄 (읽기 스레드가 넣음) */
    PEv *q;
    int nq;
    PRet *rets;
    int nrets;
    int seq;
#ifdef _WIN32
    HANDLE proc, in, out;
#else
    pid_t pid;
    int in, out;
#endif
} Peer;

static Peer **PEERS;
static int NPEERS;

static Peer *peerFind(const char *nm) {
    for (int i = 0; i < NPEERS; i++)
        if (!strcmp(PEERS[i]->name, nm)) return PEERS[i];
    return NULL;
}

/* ---- 메시지 읽기: 맨 바깥 { } 의 키 → 값 자리 (문자열 · 중첩은 건너뜀) ---- */
static const char *jskip(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p == '"') {
        p++;
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) p++;
            p++;
        }
        return *p ? p + 1 : p;
    }
    if (*p == '[' || *p == '{') {
        int d = 0;
        do {
            if (*p == '"') {
                p = jskip(p);
                continue;
            }
            if (*p == '[' || *p == '{') d++;
            else if (*p == ']' || *p == '}') d--;
            if (*p) p++;
        } while (*p && d > 0);
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']') p++;
    return p;
}

/* key 의 값 글자 (malloc) · 없으면 NULL */
static char *jfield(const char *s, const char *key) {
    const char *p = s;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '{') return NULL;
    p++;
    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',') p++;
        if (*p != '"') return NULL;
        const char *k = p + 1, *ke = jskip(p) - 1;
        p = ke + 1;
        while (*p == ' ' || *p == '\t') p++;
        if (*p != ':') return NULL;
        p++;
        while (*p == ' ' || *p == '\t') p++;
        const char *v = p, *ve = jskip(p);
        p = ve;
        if ((size_t)(ke - k) == strlen(key) && !strncmp(k, key, ke - k)) {
            size_t n = ve - v;
            char *o = malloc(n + 1);
            memcpy(o, v, n);
            o[n] = 0;
            return o;
        }
        if (!*p || *p == '}') return NULL;
    }
}

static char *jstr(const char *s, const char *key) { /* 문자열 값 (\" \\ \n 만 풂) */
    char *f = jfield(s, key);
    if (!f || f[0] != '"') {
        free(f);
        return NULL;
    }
    char *o = malloc(strlen(f) + 1), *w = o;
    for (const char *r = f + 1; *r && *r != '"'; r++) {
        if (*r == '\\' && r[1]) {
            r++;
            *w++ = *r == 'n' ? '\n' : *r == 't' ? '\t' : *r;
        } else *w++ = *r;
    }
    *w = 0;
    free(f);
    return o;
}

/* 받은 JSON 의 { } (객체) → [["이름", 값], …] (이름 · 값 짝) — compound 에서 c["이름"] 으로 꺼냄 (웹 판 objPairs 와 같음) */
#define JSON_DEEP 256 /* [ · { 를 겹칠 수 있는 깊이 ({ } 하나 = [ ] 두 겹 · value.c 는 512) */

typedef struct {
    char *b;
    size_t n, cap;
    int deep;
} JB_;

static void jbPut(JB_ *o, const char *s, size_t n) {
    while (o->n + n + 1 > o->cap) {
        o->cap = o->cap ? o->cap * 2 : 256;
        o->b = realloc(o->b, o->cap);
    }
    memcpy(o->b + o->n, s, n);
    o->n += n;
    o->b[o->n] = 0;
}

static const char *jpVal(const char *p, JB_ *o);

static const char *jpWs(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

static const char *jpVal1(const char *p, JB_ *o);

static const char *jpVal(const char *p,
                         JB_ *o) { /* 너무 깊으면 끝으로 — 닫히지 않은 글이 되어 json_parse 가 받지 않음 */
    if (++o->deep > JSON_DEEP) return p + strlen(p);
    p = jpVal1(p, o);
    o->deep--;
    return p;
}

static const char *jpVal1(const char *p, JB_ *o) {
    p = jpWs(p);
    if (*p == '"') {
        const char *e = jskip(p);
        jbPut(o, p, (size_t)(e - p));
        return e;
    }
    if (*p == '[') {
        jbPut(o, "[", 1);
        p = jpWs(p + 1);
        if (*p == ']') {
            jbPut(o, "]", 1);
            return p + 1;
        }
        for (;;) {
            p = jpVal(p, o);
            p = jpWs(p);
            if (*p == ',') {
                jbPut(o, ",", 1);
                p++;
                continue;
            }
            if (*p == ']') {
                jbPut(o, "]", 1);
                return p + 1;
            }
            return p;
        }
    }
    if (*p == '{') {
        jbPut(o, "[", 1);
        p = jpWs(p + 1);
        if (*p == '}') {
            jbPut(o, "]", 1);
            return p + 1;
        }
        for (int first = 1;; first = 0) {
            p = jpWs(p);
            if (*p != '"') return p;
            const char *e = jskip(p);
            if (!first) jbPut(o, ",", 1);
            jbPut(o, "[", 1);
            jbPut(o, p, (size_t)(e - p));
            jbPut(o, ",", 1);
            p = jpWs(e);
            if (*p == ':') p++;
            p = jpVal(p, o);
            jbPut(o, "]", 1);
            p = jpWs(p);
            if (*p == ',') {
                p++;
                continue;
            }
            if (*p == '}') {
                jbPut(o, "]", 1);
                return p + 1;
            }
            return p;
        }
    }
    const char *e = p;
    while (*e && *e != ',' && *e != ']' && *e != '}' && *e != ' ' && *e != '\t' && *e != '\r' && *e != '\n') e++;
    jbPut(o, p, (size_t)(e - p));
    return e;
}

static char *objPairs(const char *s) {
    if (!s || !strchr(s, '{')) return NULL;
    JB_ o = {0};
    jpVal(s, &o);
    return o.b;
}

char *jb_obj_pairs(const char *s) { return objPairs(s); } /* fromJson (builtins · run.c) 도 같은 규칙 */

static int jparseP(const char *s, Value *v) {
    char *t = objPairs(s);
    int r = json_parse(t ? t : s, v);
    free(t);
    return r;
}

/* 남이 보낸 값 글자가 온전한 JSON 하나인지 — 그대로 다른 메시지에 끼워 넣어도 되는지 (짝이 안 맞는 괄호 · 닫히지 않은
 * 따옴표로 다른 칸을 지어내지 못하게) */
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
        char end = *p == '[' ? ']' : '}';
        if (deep >= JSON_DEEP) return NULL;
        p = jpWs(p + 1);
        if (*p == end) return p + 1;
        for (;;) {
            if (end == '}') {
                p = jpWs(p);
                if (*p != '"' || !(p = jokStr(p))) return NULL;
                p = jpWs(p);
                if (*p++ != ':') return NULL;
            }
            if (!(p = jokVal(p, deep + 1))) return NULL;
            p = jpWs(p);
            if (*p == end) return p + 1;
            if (*p++ != ',') return NULL;
        }
    }
    const char *e = p;
    while ((*e >= '0' && *e <= '9') || (*e >= 'a' && *e <= 'z') || *e == '-' || *e == '+' || *e == '.' || *e == 'E')
        e++;
    return e > p ? e : NULL;
}

int peer_jok(const char *s) {
    const char *p = s ? jokVal(s, 0) : NULL;
    return p && !*jpWs(p);
}

static long long pmsNow(void);

static int peerHandle(Peer *P, const char *line) { /* 한 메시지 → 답 · 알림 */
    char *t = jstr(line, "t");
    if (!t) return 0;
    char *vs = jfield(line, "v");
    Value v = v_num(0);
    int bad = 0;
    if (vs) {
        int ok = jparseP(vs, &v);
        if (ok <= 0) {
            bad = 1;
            v = v_num(0);
        }
    }
    if (!strcmp(t, "ret") || !strcmp(t, "err")) {
        char *ids = jfield(line, "id");
        int id = ids ? atoi(ids) : -1;
        free(ids);
        for (int i = 0; i < P->nrets; i++)
            if (P->rets[i].id == id && !P->rets[i].done) {
                PRet *r = &P->rets[i];
                r->done = 1;
                if (!strcmp(t, "err")) {
                    r->isErr = 1;
                    r->msg = jstr(line, "msg");
                    if (!r->msg) r->msg = jb_strdup("오류");
                    v_free(&v);
                } else if (bad) {
                    r->isErr = 1;
                    r->msg =
                        jb_strdup("답에 { } (객체) 가 있습니다 — [ ] · 숫자 · 문자열 · true/false · null 만 씁니다");
                } else r->v = v;
                break;
            }
    } else if (!strcmp(t, "pong")) { /* zer.ping — 우리가 보낸 시각을 그대로 돌려받음 */
        if (vs) {
            long long d = pmsNow() - atoll(vs);
            if (d >= 0 && d < 600000) {
                pthread_mutex_lock(&P->mu);
                P->rtt = (int)d;
                pthread_mutex_unlock(&P->mu);
            }
        }
        v_free(&v);
    } else if (!strcmp(t, "ev") && !bad && P->nq < 10000) {
        char *nm = jstr(line, "name");
        if (nm) {
            P->q = jb_realloc(P->q, sizeof(PEv) * (P->nq + 1));
            P->q[P->nq].name = nm;
            P->q[P->nq].v = v;
            P->nq++;
        } else v_free(&v);
    } else v_free(&v);
    free(t);
    free(vs);
    return 1;
}

/* 들어온 것을 모두 처리 */
static void hostPump(Peer *P);
static void peerSend(Peer *P, const char *s);

static void peerPump(Peer *P) {
    if (P->kind == 3) {
        hostPump(P);
        return;
    }
    if (P->wantPing && P->st == 1) {
        long long now = pmsNow();
        if (now - P->cPing >= 2000) {
            char m[64];
            P->cPing = now;
            snprintf(m, sizeof m, "{\"t\":\"ping\",\"v\":%lld}", now);
            peerSend(P, m);
        }
    }
    if (P->kind == 1) {
        int s = jdh_ws_state(P->ws);
        P->st = s == 1 ? 1 : s == 0 ? 0 : 2;
        for (int n; (n = jdh_ws_peek(P->ws)) >= 0;) {
            char *b = malloc(n + 1);
            jdh_ws_recv(P->ws, b, n);
            b[n] = 0;
            peerHandle(P, b);
            free(b);
        }
    } else {
        pthread_mutex_lock(&P->mu);
        char **ls = P->lines;
        int n = P->nlines;
        P->lines = NULL;
        P->nlines = 0;
        pthread_mutex_unlock(&P->mu);
        for (int i = 0; i < n; i++) {
            peerHandle(P, ls[i]);
            free(ls[i]);
        }
        free(ls);
    }
}

static void peerSend(Peer *P, const char *s) {
    if (P->kind == 1) {
        jdh_ws_send(P->ws, s, (int)strlen(s), 1);
        return;
    }
    size_t n = strlen(s);
    char *b = malloc(n + 2);
    memcpy(b, s, n);
    b[n] = '\n';
    b[n + 1] = 0;
#ifdef _WIN32
    DWORD w;
    if (!WriteFile(P->in, b, (DWORD)(n + 1), &w, NULL)) P->st = 2;
#else
    if (write(P->in, b, n + 1) < 0) P->st = 2;
#endif
    free(b);
}

/* 자식 프로세스의 표준 출력 → 줄 */
static int isPong(const char *s) { /* {"t":"pong",…} 만 — 이름이 pong 인 알림은 아님 */
    const char *t = strstr(s, "\"t\"");
    if (!t) return 0;
    t += 3;
    while (*t == ' ') t++;
    if (*t != ':') return 0;
    t++;
    while (*t == ' ') t++;
    return !strncmp(t, "\"pong\"", 6);
}

static void *readerThread(void *a) {
    Peer *P = a;
    char buf[4096];
    char *acc = NULL;
    size_t al = 0;
    for (;;) {
#ifdef _WIN32
        DWORD n = 0;
        if (!ReadFile(P->out, buf, sizeof buf, &n, NULL) || !n) break;
#else
        ssize_t n = read(P->out, buf, sizeof buf);
        if (n <= 0) break;
#endif
        acc = realloc(acc, al + n + 1);
        memcpy(acc + al, buf, n);
        al += n;
        acc[al] = 0;
        char *s = acc, *e;
        while ((e = memchr(s, '\n', al - (s - acc)))) {
            *e = 0;
            if (e > s && e[-1] == '\r') e[-1] = 0;
            /* zer.ping 의 pong — 받은 자리에서 잼 */
            if (*s && strlen(s) < 120 && isPong(s)) {
                char *v = strstr(s, "\"v\"");
                v = v ? strchr(v + 3, ':') : NULL;
                if (v) {
                    long long d = pmsNow() - atoll(v + 1);
                    pthread_mutex_lock(&P->mu);
                    if (d >= 0 && d < 600000) P->rtt = (int)d;
                    pthread_mutex_unlock(&P->mu);
                    s = e + 1;
                    continue;
                }
            }
            if (*s) {
                pthread_mutex_lock(&P->mu);
                P->lines = realloc(P->lines, sizeof(char *) * (P->nlines + 1));
                P->lines[P->nlines++] = jb_strdup(s);
                pthread_mutex_unlock(&P->mu);
            }
            s = e + 1;
        }
        al -= s - acc;
        memmove(acc, s, al);
    }
    free(acc);
    P->st = 2;
    return NULL;
}
