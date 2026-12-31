/* n1_client.c — http · ws 요청 (받는 쪽)
 * net.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#define SECURITY_WIN32
#include <security.h>
#include <schannel.h>
#include <wincrypt.h>
#include <ncrypt.h>
#else
#include <unistd.h>
#include <errno.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#endif

#define NET_CLI 64 /* 클라이언트 (http_request · ws_open) */
#define NET_ACC 192 /* 서버가 받은 접속 (요청 · WebSocket) */
#define NET_SRV 8
#define NET_MAX (NET_CLI + NET_ACC + NET_SRV)
#define NET_CAP (16 << 20)
/* 서버를 지키는 한도 (보안 점검 · 0.8.8) — 한 클라이언트가 게임을 멈추거나 메모리를 바닥내지 못하게
 *   NET_PEND: 받은 접속 스레드 (머리 · 본문을 받는 중 포함) · NET_WSMAX: 서버 WebSocket (HTTP 자리를 남김) ·
 *     REQ_BUDGET: 받는 중 · 답을 기다리는 요청 본문의 합
 *   SRV_DEADLINE: 머리 + 본문을 다 받을 때까지 (초) · SRV_SNDTIMEO: 보내기 한 번이 막히는 한도 · WS_IDLE: 조용하면
 *     ping, 한 번 더 조용하면 닫음 */
#define NET_PEND (NET_ACC + 32)
#define NET_WSMAX 128
#define REQ_BUDGET (256LL << 20)
#define SRV_DEADLINE 30
#define SRV_SNDTIMEO 30000
#define WS_IDLE 60000

enum { K_HTTP = 1, K_WS, K_SRV, K_REQ };

typedef struct Msg {
    unsigned char *b;
    int n, shut;
    struct Msg *next;
} Msg; /* shut: 보낸 뒤 연결을 닫음 (close 틀) */

typedef struct {
    int kind, id, released, running;
    /* http */
    int status;
    unsigned char *body;
    int blen;
    char *method, *url, *headers;
    unsigned char *req;
    int reqn;
    /* ws */
    int wstate;
    Msg *head, *tail;
    int qbytes;
    /* 서버: srv = 받은 서버 번호 (0 = 클라이언트) · sk = 소켓 · ready = 꺼낼 수 있음 · taken = 꺼냄 · seq = 받은 차례
     *   K_SRV: port · K_REQ: method · url (경로) · headers · req (본문) · addr · 답 (done · rst · rhead · rbody) */
    /* tls = 받은 연결의 Tls · cred = 서버의 TCred */
    int srv, ready, taken, done, port, rst, rn;
    unsigned seq;
    long long sk;
    char addr[64];
    char *rhead;
    unsigned char *rbody;
    void *tls, *cred;
    /* 서버 WebSocket 의 보낼 큐 — 쓰기 스레드가 MU 없이 보냄 (게임 스레드는 큐에 넣기만) */
    Msg *oh, *ot;
    int obytes, wexit, wdead;
    int rtt; /* 마지막 핑의 걸린 시간 (ms · -1 = 아직 모름) — 서버 = WebSocket ping → pong (jdh_ws_ping) · 클라이언트 = 규약 {"t":"pong"} (wsPush) · jdh_ws_rtt (zer.ping) */
    char *
        proto; /* 클라이언트 WebSocket 의 하위 프로토콜 (Sec-WebSocket-Protocol · Locmitt 의 MQTT 중계 = "mqtt") — jdh_ws_open_proto */
    int limBytes, limRate; /* K_SRV: jdh_srv_limit — 본문 · 메시지 최대 바이트 (0 = 16MB) · 초당 횟수 (0 = 제한 없음) */
    /* K_SRV: 디스크에서 읽은 인증서 — A = .pfx 또는 PEM 인증서 · B = 비밀번호 또는 PEM 개인 키 · 바뀐 시각 (다시
     * 읽기) */
    char *tlsA, *tlsB;
    int tlsPem, tlsReloads;
    long long tlsMa, tlsMb, tlsChk;
    long long tReady; /* K_REQ: 받은 시각 (ms) — 답할 때 걸린 시간 */
    /* K_SRV: 최근 1024 요청의 걸린 시간 (ms · 고리) · 가장 느린 것 · 마지막 경고 시각 */
    int *lat, latAt, nlat, slowMs;
    char slowPath[160];
    long long warnAt;
    struct SvMount *mounts;
    char *cors;
    int corsSet;
    long long nstatic; /* K_SRV: zer.serve 의 정적 파일 · zer.cors 정책 (corsSet 0 = 기본 "*") · 보낸 정적 파일 수 */
#ifdef _WIN32
    HINTERNET h, hc;
#else
    int fd;
    void *ts; /* ts = https · wss 의 Ts (평문이면 NULL) */
#endif
} Conn;

static Conn CN[NET_MAX];

static long long msNow(void) { /* 단조 시계 (ms) — 핑 재기 */
#ifdef _WIN32
    return (long long)GetTickCount64();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

static pthread_mutex_t MU = PTHREAD_MUTEX_INITIALIZER;
static int GEN;

static char *sdup(const char *s) {
    size_t n = strlen(s ? s : "");
    char *r = malloc(n + 1);
    memcpy(r, s ? s : "", n);
    r[n] = 0;
    return r;
}

static int slotCount(int acc) { /* MU 를 잡은 채로 — acc: 0 클라이언트 · 1 받은 접속 · 2 서버 */
    int n = 0;
    for (int i = 0; i < NET_MAX; i++)
        if (CN[i].kind) {
            int a = CN[i].kind == K_SRV ? 2 : CN[i].kind == K_REQ || CN[i].srv ? 1 : 0;
            n += a == acc;
        }
    return n;
}

static Conn *slotNew(int kind) { /* MU 를 잡은 채로 */
    for (int i = 0; i < NET_MAX; i++)
        if (!CN[i].kind) {
            Conn *c = &CN[i];
            memset(c, 0, sizeof *c);
            c->kind = kind;
            c->id = i + 1 + (++GEN % 30000) * NET_MAX;
            c->status = -1;
            c->sk = -1;
#ifndef _WIN32
            c->fd = -1;
#endif
            return c;
        }
    return NULL;
}

static Conn *slotOf(int id, int kind) {
    if (id <= 0) return NULL;
    Conn *c = &CN[(id - 1) % NET_MAX];
    return c->kind == kind && c->id == id && !c->released ? c : NULL;
}

static void msgFree(Msg *m) {
    while (m) {
        Msg *n = m->next;
        free(m->b);
        free(m);
        m = n;
    }
}

static void slotFree(Conn *c) { /* MU 를 잡은 채로 */
    free(c->proto);
    c->proto = NULL;
    free(c->cors);
    free(c->lat);
    free(c->tlsA);
    if (c->tlsB) {
        memset(c->tlsB, 0, strlen(c->tlsB));
        free(c->tlsB);
    }
    free(c->body);
    free(c->method);
    free(c->url);
    free(c->headers);
    free(c->req);
    free(c->rhead);
    free(c->rbody);
    msgFree(c->head);
    msgFree(c->oh);
    memset(c, 0, sizeof *c);
}

static int grow(unsigned char **b, int *n, int *cap, const unsigned char *p, int k) {
    if (*n + k > NET_CAP) return 0;
    if (*n + k + 1 > *cap) {
        *cap = (*n + k + 1) * 2;
        *b = realloc(*b, *cap);
    }
    memcpy(*b + *n, p, k);
    *n += k;
    (*b)[*n] = 0;
    return 1;
}

static long long pongAt(const unsigned char *b,
                        int n) { /* {"t":"pong","v":보낸 시각} 이면 그 시각 · 아니면 -1 (zer.ping) */
    if (n < 14 || n > 120) return -1;
    char s[128];
    memcpy(s, b, n);
    s[n] = 0;
    const char *t = strstr(s, "\"t\"");
    if (!t) return -1; /* 종류가 pong 일 때만 ("t":"pong") — 이름이 pong 인 알림 ({"t":"ev","name":"pong"}) 은 그대로 */
    t += 3;
    while (*t == ' ') t++;
    if (*t != ':') return -1;
    t++;
    while (*t == ' ') t++;
    if (strncmp(t, "\"pong\"", 6)) return -1;
    char *v = strstr(s, "\"v\"");
    if (!v) return -1;
    v = strchr(v + 3, ':');
    if (!v) return -1;
    return atoll(v + 1);
}

static void wsPush(Conn *c, unsigned char *b, int n) { /* b 는 넘겨받음 */
    /* 클라이언트 (zer.connect): zer.ping 의 pong 은 받은 그 자리에서 잼 (게임이 꺼낼 때까지 기다린 시간이 들지 않게)
     * · 큐에 넣지 않음 */
    if (!c->srv) {
        long long ts = pongAt(b, n);
        if (ts >= 0) {
            long long d = msNow() - ts;
            pthread_mutex_lock(&MU);
            if (d >= 0 && d < 600000) c->rtt = (int)d;
            pthread_mutex_unlock(&MU);
            free(b);
            return;
        }
    }
    pthread_mutex_lock(&MU);
    if (c->released || c->qbytes + n > NET_CAP) {
        free(b);
        pthread_mutex_unlock(&MU);
        return;
    }
    Msg *m = malloc(sizeof *m);
    m->b = b;
    m->n = n;
    m->shut = 0;
    m->next = NULL;
    if (c->tail) c->tail->next = m;
    else c->head = m;
    c->tail = m;
    c->qbytes += n;
    pthread_mutex_unlock(&MU);
}

static int startsWith(const char *s, const char *p) { return !strncmp(s, p, strlen(p)); }

/* ================= 전송 ================= */
#ifdef _WIN32
static HINTERNET SES;

static HINTERNET ses(void) {
    if (!SES) {
        SES = WinHttpOpen(L"jdh-game", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                          WINHTTP_NO_PROXY_BYPASS, 0);
        if (SES) WinHttpSetTimeouts(SES, 15000, 15000, 30000, 30000);
    }
    return SES;
}

/* 주소 → 연결 · 요청 (ws · wss 는 http · https 로 바꿔 엶) */
static HINTERNET openReq(const char *url, const char *method, HINTERNET *hc) {
    char fixed[4096];
    if (startsWith(url, "wss://")) snprintf(fixed, sizeof fixed, "https://%s", url + 6);
    else if (startsWith(url, "ws://")) snprintf(fixed, sizeof fixed, "http://%s", url + 5);
    else snprintf(fixed, sizeof fixed, "%s", url);
    static const int W = 4096;
    wchar_t *wurl = malloc(sizeof(wchar_t) * W), *host = malloc(sizeof(wchar_t) * 512),
            *path = malloc(sizeof(wchar_t) * W * 2), *extra = malloc(sizeof(wchar_t) * W), wm[16];
    HINTERNET r = NULL;
    *hc = NULL;
    if (MultiByteToWideChar(CP_UTF8, 0, fixed, -1, wurl, W) && MultiByteToWideChar(CP_UTF8, 0, method, -1, wm, 16)) {
        URL_COMPONENTS uc;
        memset(&uc, 0, sizeof uc);
        uc.dwStructSize = sizeof uc;
        uc.lpszHostName = host;
        uc.dwHostNameLength = 512;
        uc.lpszUrlPath = path;
        uc.dwUrlPathLength = W;
        uc.lpszExtraInfo = extra;
        uc.dwExtraInfoLength = W;
        if (WinHttpCrackUrl(wurl, 0, 0, &uc) && ses()) {
            wcsncat(path, extra, W - 1);
            *hc = WinHttpConnect(ses(), host, uc.nPort, 0);
            if (*hc)
                r = WinHttpOpenRequest(*hc, wm, *path ? path : L"/", NULL, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES,
                                       uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
            if (!r && *hc) {
                WinHttpCloseHandle(*hc);
                *hc = NULL;
            }
        }
    }
    free(wurl);
    free(host);
    free(path);
    free(extra);
    return r;
}

static wchar_t *wideHeaders(const char *h) { /* "이름: 값\n…" → "이름: 값\r\n…" */
    if (!h || !*h) return NULL;
    size_t n = strlen(h);
    char *t = malloc(n * 2 + 3), *w = t;
    for (const char *p = h; *p; p++) {
        if (*p == '\r') continue;
        if (*p == '\n') {
            *w++ = '\r';
            *w++ = '\n';
        } else *w++ = *p;
    }
    if (w > t && w[-1] != '\n') {
        *w++ = '\r';
        *w++ = '\n';
    }
    *w = 0;
    int k = MultiByteToWideChar(CP_UTF8, 0, t, -1, NULL, 0);
    wchar_t *o = malloc(sizeof(wchar_t) * (k + 1));
    MultiByteToWideChar(CP_UTF8, 0, t, -1, o, k);
    free(t);
    return o;
}

static void httpRun(Conn *c, int *status, unsigned char **body, int *blen) {
    HINTERNET hc, r = openReq(c->url, c->method, &hc);
    if (!r) return;
    wchar_t *wh = wideHeaders(c->headers);
    if (WinHttpSendRequest(r, wh ? wh : WINHTTP_NO_ADDITIONAL_HEADERS, wh ? (DWORD)-1L : 0,
                           c->reqn ? c->req : WINHTTP_NO_REQUEST_DATA, (DWORD)c->reqn, (DWORD)c->reqn, 0) &&
        WinHttpReceiveResponse(r, NULL)) {
        DWORD st = 0, sz = sizeof st;
        int cap = 0, ok = 1;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st,
                            &sz, WINHTTP_NO_HEADER_INDEX);
        unsigned char *buf = malloc(65536);
        for (;;) {
            DWORD got = 0;
            if (!WinHttpReadData(r, buf, 65536, &got)) {
                ok = 0;
                break;
            }
            if (!got) break;
            if (!grow(body, blen, &cap, buf, (int)got)) {
                ok = 0;
                break;
            }
        }
        free(buf);
        if (ok) *status = (int)st;
        else {
            free(*body);
            *body = NULL;
            *blen = 0;
        }
    }
    free(wh);
    WinHttpCloseHandle(r);
    WinHttpCloseHandle(hc);
}

static int wsConnect(Conn *c) {
    HINTERNET hc, r = openReq(c->url, "GET", &hc);
    if (!r) return 0;
    HINTERNET ws = NULL;
    wchar_t ph[160] = L"";
    if (c->proto && *c->proto) {
        _snwprintf(ph, 159, L"Sec-WebSocket-Protocol: %hs", c->proto);
        ph[159] = 0;
    }
    if (WinHttpSetOption(r, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, NULL, 0) &&
        WinHttpSendRequest(r, ph[0] ? ph : WINHTTP_NO_ADDITIONAL_HEADERS, ph[0] ? (DWORD)-1L : 0,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(r, NULL))
        ws = WinHttpWebSocketCompleteUpgrade(r, 0);
    WinHttpCloseHandle(r);
    if (!ws) {
        WinHttpCloseHandle(hc);
        return 0;
    }
    /* 메시지는 언제 올지 모름 */
    {
        DWORD inf = 0xFFFFFFFF;
        WinHttpSetOption(ws, WINHTTP_OPTION_RECEIVE_TIMEOUT, &inf, sizeof inf);
    }
    pthread_mutex_lock(&MU);
    c->h = ws;
    c->hc = hc;
    pthread_mutex_unlock(&MU);
    return 1;
}

static void wsLoop(Conn *c) {
    unsigned char *buf = malloc(65536), *acc = NULL;
    int an = 0, cap = 0;
    for (;;) {
        DWORD got = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE ty;
        if (WinHttpWebSocketReceive(c->h, buf, 65536, &got, &ty) != NO_ERROR ||
            ty == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE)
            break;
        if (!grow(&acc, &an, &cap, buf, (int)got)) break;
        if (ty == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE || ty == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
            wsPush(c, acc ? acc : calloc(1, 1), an);
            acc = NULL;
            an = 0;
            cap = 0;
        }
    }
    free(buf);
    free(acc);
    pthread_mutex_lock(&MU);
    HINTERNET h = c->h, hc = c->hc;
    c->h = NULL;
    c->hc = NULL;
    pthread_mutex_unlock(&MU);
    if (h) WinHttpCloseHandle(h);
    if (hc) WinHttpCloseHandle(hc);
}

static int wsSendRaw(Conn *c, const void *d, int n, int text) { /* MU 를 잡은 채로 */
    return c->h && WinHttpWebSocketSend(c->h,
                                        text ? WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE
                                             : WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE,
                                        (PVOID)d, (DWORD)n) == NO_ERROR;
}

/* MU 를 잡은 채로 — 받는 쪽이 닫힘을 받고 끝남 */
static void wsShut(Conn *c) {
    if (c->h) WinHttpWebSocketShutdown(c->h, 1000, NULL, 0);
}
#else
/* ---- 소켓 (http · ws) + OpenSSL (https · wss) ---- */
#include "../ossl.h"
static int sendAll(int fd, const void *b, size_t n);

static int cxSend(int fd, Ts *t, const void *b, size_t n) { return t ? tsWrite(t, b, n) : sendAll(fd, b, n); }

static int cxRecv(int fd, Ts *t, void *b, int n) { return t ? tsRead(t, b, n) : (int)recv(fd, b, (size_t)n, 0); }

static int cxRecvN(int fd, Ts *t, void *b, size_t n) {
    char *p = b;
    while (n) {
        int k = cxRecv(fd, t, p, (int)(n > (1u << 30) ? (1u << 30) : n));
        if (k <= 0) return 0;
        p += k;
        n -= (size_t)k;
    }
    return 1;
}

/* url 이 scheme (평문) 또는 sscheme (TLS) 로 시작하면 연결 · *tls = TLS 인지 · name = 인증서를 확인할 이름 (포트 · [] 뺌) */
static int dial(const char *url, const char *scheme, const char *sscheme, int *tls, char *host, size_t hn, char *path,
                size_t pn, char *name, size_t nn) {
    *tls = startsWith(url, sscheme);
    if (!*tls && !startsWith(url, scheme)) return -1;
    const char *p = url + strlen(*tls ? sscheme : scheme), *sl = strchr(p, '/');
    size_t L = sl ? (size_t)(sl - p) : strlen(p);
    if (L >= hn || L >= nn) return -1;
    /* 주소에 섞인 줄 바꿈으로 다른 머리를 끼워 넣지 못하게 (Windows 의 WinHTTP 도 받지 않음) */
    for (const char *q = url; *q; q++)
        if ((unsigned char)*q < 0x20) return -1;
    memcpy(host, p, L);
    host[L] = 0;
    /* 빈칸은 %20 (WinHTTP 와 같음) */
    {
        size_t w = 0;
        for (const char *q = sl ? sl : "/"; *q && w + 4 < pn; q++) {
            if (*q == ' ') {
                memcpy(path + w, "%20", 3);
                w += 3;
            } else path[w++] = *q;
        }
        path[w] = 0;
    }
    snprintf(name, nn, "%s", host);
    const char *port = *tls ? "443" : "80";
    /* [IPv6]:포트 */
    if (name[0] == '[') {
        char *e = strchr(name, ']');
        if (!e) return -1;
        if (e[1] == ':') port = e + 2;
        *e = 0;
        memmove(name, name + 1, strlen(name));
    } else {
        char *co = strrchr(name, ':');
        if (co) {
            *co = 0;
            port = co + 1;
        }
    }
    struct addrinfo hints, *ai = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(name, port, &hints, &ai) || !ai) return -1;
    int fd = -1;
    /* 주소를 차례로 (localhost = ::1 먼저인데 서버는 IPv4 만 여는 경우 등) */
    for (struct addrinfo *a = ai; a && fd < 0; a = a->ai_next) {
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd >= 0 && connect(fd, a->ai_addr, a->ai_addrlen)) {
            close(fd);
            fd = -1;
        }
    }
    /* 머리 · 본문을 따로 보내도 Nagle 로 늦지 않게 (zer.ping) */
    if (fd >= 0) {
        int one = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    }
    freeaddrinfo(ai);
    return fd;
}

static int sendAll(int fd, const void *b, size_t n) {
    const char *p = b;
    while (n) {
        ssize_t k = send(fd, p, n, MSG_NOSIGNAL);
        if (k <= 0) return 0;
        p += k;
        n -= (size_t)k;
    }
    return 1;
}

static int recvN(int fd, void *b, size_t n) {
    char *p = b;
    while (n) {
        ssize_t k = recv(fd, p, n, 0);
        if (k <= 0) return 0;
        p += k;
        n -= (size_t)k;
    }
    return 1;
}

/* 답 읽기: 머리가 말한 길이와 실제 본문을 맞춰 봄 — 덜 왔거나 길이를 두 가지로 말하면 실패 (0) · 더 왔으면 말한
 * 만큼만 · chunked 는 풀어서 */
static int hdrGet(const char *h, const char *name, char *out, size_t n);
static long long hdrLength(const char *hd);
static int lowEq(const char *a, const char *b, size_t n);
static void hdrPut(char **w, const char *uh);

static int httpAnswer(const char *method, unsigned char *all, int an, int *status, unsigned char **body, int *blen) {
    char *a = (char *)all;
    int at = 0, st = 0;
    char *hd = NULL;
    for (;;) {
        char *sep = strstr(a + at, "\r\n\r\n");
        if (!sep || strncmp(a + at, "HTTP/1.", 7) || sscanf(a + at, "HTTP/%*s %d", &st) != 1 || st < 100 || st > 999)
            return 0;
        free(hd);
        char *l1 = strstr(a + at, "\r\n");
        size_t L = l1 < sep ? (size_t)(sep - l1 - 2) : 0;
        hd = malloc(L + 1);
        size_t w = 0;
        for (size_t i = 0; i < L; i++)
            if (l1[2 + i] != '\r') hd[w++] = l1[2 + i];
        hd[w] = 0;
        at = (int)(sep + 4 - a);
        if (st >= 200) break; /* 100 · 103 = 아직 진짜 답이 아님 */
    }
    char te[64] = "";
    hdrGet(hd, "transfer-encoding", te, sizeof te);
    long long len = hdrLength(hd);
    free(hd);
    int have = an - at, none = !strcmp(method, "HEAD") || st == 204 || st == 304;
    unsigned char *b = malloc((size_t)have + 1);
    int n = 0, ok = 1;
    if (none)
        ;
    else if (*te) {
        if (strlen(te) != 7 || !lowEq(te, "chunked", 7)) ok = 0;
        for (int p = at; ok;) {
            long long k = 0;
            int dg = 0;
            char c;
            while (p < an && dg < 9 &&
                   (c = a[p], (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
                k = k * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
                p++;
                dg++;
            }
            while (p < an && a[p] != '\n') p++; /* 덧붙임 (;…) 은 버림 */
            if (!dg || dg > 8 || p >= an) {
                ok = 0;
                break;
            }
            p++;
            if (!k) break;
            if (k > an - p - 2 || a[p + k] != '\r' || a[p + k + 1] != '\n') {
                ok = 0;
                break;
            }
            memcpy(b + n, a + p, (size_t)k);
            n += (int)k;
            p += (int)k + 2;
        }
    } else if (len == -2 || len > have) ok = 0;
    else {
        n = len >= 0 ? (int)len : have;
        memcpy(b, a + at, (size_t)n);
    }
    if (!ok) {
        free(b);
        return 0;
    }
    b[n] = 0;
    *body = b;
    *blen = n;
    *status = st;
    return 1;
}

static void httpRun(Conn *c, int *status, unsigned char **body, int *blen) {
    char host[256], path[2048], name[256];
    int tls;
    int fd = dial(c->url, "http://", "https://", &tls, host, sizeof host, path, sizeof path, name, sizeof name);
    if (fd < 0) return;
    struct timeval tv = {30, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    Ts *t = NULL;
    if (tls && !(t = tsConnect(fd, name))) {
        close(fd);
        return;
    } /* 인증서가 맞지 않거나 OpenSSL 이 없음 */
    size_t hl = strlen(c->headers ? c->headers : "");
    char *head = malloc(strlen(path) + hl * 2 + 512), *w = head;
    w += sprintf(w, "%s %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\nContent-Length: %d\r\n", c->method, path, host,
                 c->reqn);
    hdrPut(&w, c->headers ? c->headers : ""); /* 길이 · 연결 머리는 위에서 붙인 것만 */
    *w++ = '\r';
    *w++ = '\n';
    unsigned char *all = NULL;
    int an = 0, cap = 0,
        ok = cxSend(fd, t, head, (size_t)(w - head)) && (!c->reqn || cxSend(fd, t, c->req, (size_t)c->reqn));
    free(head);
    unsigned char *buf = malloc(65536);
    while (ok) {
        int k = cxRecv(fd, t, buf, 65536);
        if (k < 0) ok = 0;
        if (k <= 0) break;
        if (!grow(&all, &an, &cap, buf, k)) ok = 0;
    }
    free(buf);
    tsEnd(t);
    close(fd);
    if (ok && all) httpAnswer(c->method, all, an, status, body, blen);
    free(all);
}

static int wsConnect(Conn *c) {
    char host[256], path[2048], name[256];
    int tls;
    int fd = dial(c->url, "ws://", "wss://", &tls, host, sizeof host, path, sizeof path, name, sizeof name);
    if (fd < 0) return 0;
    Ts *t = NULL;
    if (tls) {
        struct timeval tv = {15, 0};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        t = tsConnect(fd, name);
        if (!t) {
            close(fd);
            return 0;
        }
    }
    char req[3200];
    int n = snprintf(req, sizeof req,
                     "GET %s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: "
                     "dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n%s%s%s\r\n",
                     path, host, c->proto && *c->proto ? "Sec-WebSocket-Protocol: " : "",
                     c->proto && *c->proto ? c->proto : "", c->proto && *c->proto ? "\r\n" : "");
    char resp[4096];
    int rn = 0, ok = cxSend(fd, t, req, (size_t)n);
    while (ok && rn < (int)sizeof resp - 1) {
        if (!cxRecvN(fd, t, resp + rn, 1)) {
            ok = 0;
            break;
        }
        rn++;
        resp[rn] = 0;
        if (rn >= 4 && !strcmp(resp + rn - 4, "\r\n\r\n")) break;
    }
    char acc[64] = "";
    hdrGet(resp, "sec-websocket-accept", acc, sizeof acc);
    {
        size_t L = strlen(acc);
        if (L && acc[L - 1] == '\r') acc[L - 1] = 0;
    }
    if (!ok || strncmp(resp, "HTTP/1.1 101", 12) ||
        strcmp(acc, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=")) { /* 정말 WebSocket 서버인지 (위 열쇠의 답) */
        tsEnd(t);
        close(fd);
        return 0;
    }
    /* 열린 뒤에는 끝없이 기다림 (평문과 같게) */
    if (t) {
        struct timeval tv = {0, 0};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    }
    pthread_mutex_lock(&MU);
    c->fd = fd;
    c->ts = t;
    pthread_mutex_unlock(&MU);
    return 1;
}

static int wsFrame(int fd, Ts *t, int op, const void *d, int n) { /* 보내는 쪽은 가림 (mask) */
    unsigned char h[14];
    int k = 0;
    h[k++] = (unsigned char)(0x80 | op);
    if (n < 126) h[k++] = (unsigned char)(0x80 | n);
    else if (n < 65536) {
        h[k++] = 0x80 | 126;
        h[k++] = (unsigned char)(n >> 8);
        h[k++] = (unsigned char)n;
    } else {
        h[k++] = 0x80 | 127;
        for (int i = 7; i >= 0; i--) h[k++] = (unsigned char)(((unsigned long long)n >> (8 * i)) & 255);
    }
    unsigned char mk[4] = {0x12, 0x34, 0x56, 0x78};
    memcpy(h + k, mk, 4);
    k += 4;
    unsigned char *m = malloc(n ? n : 1);
    for (int i = 0; i < n; i++) m[i] = ((const unsigned char *)d)[i] ^ mk[i & 3];
    int ok = cxSend(fd, t, h, (size_t)k) && (!n || cxSend(fd, t, m, (size_t)n));
    free(m);
    return ok;
}

static void wsLoop(Conn *c) {
    int fd = c->fd;
    Ts *t = c->ts;
    unsigned char *acc = NULL;
    int an = 0, cap = 0;
#define recvN(f, b, n) cxRecvN(f, t, b, n)
    for (;;) {
        unsigned char h[2];
        if (!recvN(fd, h, 2)) break;
        int op = h[0] & 15, fin = h[0] & 0x80, masked = h[1] & 0x80;
        unsigned long long len = h[1] & 127;
        if (len == 126) {
            unsigned char e[2];
            if (!recvN(fd, e, 2)) break;
            len = (unsigned long long)e[0] << 8 | e[1];
        } else if (len == 127) {
            unsigned char e[8];
            if (!recvN(fd, e, 8)) break;
            len = 0;
            for (int i = 0; i < 8; i++) len = len << 8 | e[i];
        }
        unsigned char mk[4] = {0, 0, 0, 0};
        if (masked && !recvN(fd, mk, 4)) break;
        if (len > NET_CAP) break;
        unsigned char *p = malloc(len ? (size_t)len : 1);
        if (len && !recvN(fd, p, (size_t)len)) {
            free(p);
            break;
        }
        if (masked)
            for (unsigned long long i = 0; i < len; i++) p[i] ^= mk[i & 3];
        if (op == 8) {
            free(p);
            break;
        }
        if (op == 9) {
            pthread_mutex_lock(&MU);
            if (c->fd >= 0) wsFrame(fd, t, 10, p, (int)len);
            pthread_mutex_unlock(&MU);
            free(p);
            continue;
        }
        if (op == 10) {
            free(p);
            continue;
        }
        int okg = grow(&acc, &an, &cap, p, (int)len);
        free(p);
        if (!okg) break;
        if (fin) {
            wsPush(c, acc ? acc : calloc(1, 1), an);
            acc = NULL;
            an = 0;
            cap = 0;
        }
    }
#undef recvN
    free(acc);
    pthread_mutex_lock(&MU);
    c->fd = -1;
    c->ts = NULL;
    pthread_mutex_unlock(&MU);
    tsEnd(t);
    close(fd);
}

static int wsSendRaw(Conn *c, const void *d, int n, int text) {
    return c->fd >= 0 && wsFrame(c->fd, c->ts, text ? 1 : 2, d, n);
}

static void wsShut(Conn *c) {
    if (c->fd >= 0) {
        wsFrame(c->fd, c->ts, 8, "\x03\xe8", 2);
        shutdown(c->fd, SHUT_RDWR);
    }
}
#endif

/* ================= 스레드 ================= */
static void *httpThread(void *a) {
    Conn *c = a;
    int st = 0, blen = 0;
    unsigned char *body = NULL;
    httpRun(c, &st, &body, &blen);
    pthread_mutex_lock(&MU);
    c->running = 0;
    if (c->released) {
        free(body);
        slotFree(c);
    } else {
        c->body = body;
        c->blen = blen;
        c->status = st;
    }
    pthread_mutex_unlock(&MU);
    return NULL;
}

static void *wsThread(void *a) {
    Conn *c = a;
    int ok = wsConnect(c);
    pthread_mutex_lock(&MU);
    c->wstate = ok ? 1 : -1;
    int rel = c->released;
    pthread_mutex_unlock(&MU);
    if (ok) {
        if (rel) {
            pthread_mutex_lock(&MU);
            wsShut(c);
            pthread_mutex_unlock(&MU);
        }
        wsLoop(c);
    }
    pthread_mutex_lock(&MU);
    c->running = 0;
    if (c->wstate == 1) c->wstate = 2;
    if (c->released) slotFree(c);
    pthread_mutex_unlock(&MU);
    return NULL;
}

static int spawn(void *(*fn)(void *), Conn *c) {
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    c->running = 1;
    int r = pthread_create(&t, &at, fn, c);
    pthread_attr_destroy(&at);
    return !r;
}

/* ================= 서버 (jdh_srv_* · 소켓 — Windows 와 그 밖이 같은 코드) ================= */
