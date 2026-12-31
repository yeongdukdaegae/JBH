/* 사용자 라이브러리 (JDH) 의 네트워크 — "network" (에디터의 JBX_BOOT 의 NET 과 같은 뜻) · "server" (EXE 에서만)
 *   HTTP 요청 · WebSocket. 모두 기다리지 않음: 요청을 걸어 두고 다음 프레임 · 명령에서 상태를 물어봄.
 *   Windows: WinHTTP (http · https · ws · wss).  리눅스: 소켓 + 시스템 OpenSSL (ossl.h · 실행 중에 불러 씀 · 없으면 https · wss 만 안 됨).
 *   한도: 동시에 64개 · 응답 본문과 WebSocket 에 쌓인 메시지는 16MB 까지.
 *   서버 (jdh_srv_*): 소켓 (Windows 는 Winsock) 으로 한 포트에서 HTTP 와 WebSocket 을 받음 · 접속마다 스레드 하나 · TLS = Windows SChannel · 리눅스 OpenSSL (.pfx).
 *     서버 8개 · 받은 접속 192개 · 요청은 답하면 연결을 닫음 (Connection: close) · 30초 안에 답하지 않으면 503.
 */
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

#define NET_CLI 64    /* 클라이언트 (http_request · ws_open) */
#define NET_ACC 192   /* 서버가 받은 접속 (요청 · WebSocket) */
#define NET_SRV 8
#define NET_MAX (NET_CLI + NET_ACC + NET_SRV)
#define NET_CAP (16 << 20)
/* 서버를 지키는 한도 (보안 점검 · 0.8.8) — 한 클라이언트가 게임을 멈추거나 메모리를 바닥내지 못하게
 *   NET_PEND: 받은 접속 스레드 (머리 · 본문을 받는 중 포함) · NET_WSMAX: 서버 WebSocket (HTTP 자리를 남김) · REQ_BUDGET: 받는 중 · 답을 기다리는 요청 본문의 합
 *   SRV_DEADLINE: 머리 + 본문을 다 받을 때까지 (초) · SRV_SNDTIMEO: 보내기 한 번이 막히는 한도 · WS_IDLE: 조용하면 ping, 한 번 더 조용하면 닫음 */
#define NET_PEND (NET_ACC + 32)
#define NET_WSMAX 128
#define REQ_BUDGET (256LL << 20)
#define SRV_DEADLINE 30
#define SRV_SNDTIMEO 30000
#define WS_IDLE 60000
enum { K_HTTP = 1, K_WS, K_SRV, K_REQ };
typedef struct Msg { unsigned char *b; int n, shut; struct Msg *next; } Msg;   /* shut: 보낸 뒤 연결을 닫음 (close 틀) */
typedef struct {
    int kind, id, released, running;
    /* http */
    int status; unsigned char *body; int blen;
    char *method, *url, *headers; unsigned char *req; int reqn;
    /* ws */
    int wstate; Msg *head, *tail; int qbytes;
    /* 서버: srv = 받은 서버 번호 (0 = 클라이언트) · sk = 소켓 · ready = 꺼낼 수 있음 · taken = 꺼냄 · seq = 받은 차례
     *   K_SRV: port · K_REQ: method · url (경로) · headers · req (본문) · addr · 답 (done · rst · rhead · rbody) */
    int srv, ready, taken, done, port, rst, rn; unsigned seq; long long sk; char addr[64]; char *rhead; unsigned char *rbody; void *tls, *cred;   /* tls = 받은 연결의 Tls · cred = 서버의 TCred */
    Msg *oh, *ot; int obytes, wexit, wdead;   /* 서버 WebSocket 의 보낼 큐 — 쓰기 스레드가 MU 없이 보냄 (게임 스레드는 큐에 넣기만) */
    int rtt;   /* 마지막 핑의 걸린 시간 (ms · -1 = 아직 모름) — 서버 = WebSocket ping → pong (jdh_ws_ping) · 클라이언트 = 규약 {"t":"pong"} (wsPush) · jdh_ws_rtt (zer.ping) */
    char *proto;   /* 클라이언트 WebSocket 의 하위 프로토콜 (Sec-WebSocket-Protocol · Locmitt 의 MQTT 중계 = "mqtt") — jdh_ws_open_proto */
    int limBytes, limRate;   /* K_SRV: jdh_srv_limit — 본문 · 메시지 최대 바이트 (0 = 16MB) · 초당 횟수 (0 = 제한 없음) */
    char *tlsA, *tlsB; int tlsPem, tlsReloads; long long tlsMa, tlsMb, tlsChk;   /* K_SRV: 디스크에서 읽은 인증서 — A = .pfx 또는 PEM 인증서 · B = 비밀번호 또는 PEM 개인 키 · 바뀐 시각 (다시 읽기) */
    long long tReady;   /* K_REQ: 받은 시각 (ms) — 답할 때 걸린 시간 */
    int *lat, latAt, nlat, slowMs; char slowPath[160]; long long warnAt;   /* K_SRV: 최근 1024 요청의 걸린 시간 (ms · 고리) · 가장 느린 것 · 마지막 경고 시각 */
    struct SvMount *mounts; char *cors; int corsSet; long long nstatic;   /* K_SRV: zer.serve 의 정적 파일 · zer.cors 정책 (corsSet 0 = 기본 "*") · 보낸 정적 파일 수 */
#ifdef _WIN32
    HINTERNET h, hc;
#else
    int fd; void *ts;   /* ts = https · wss 의 Ts (평문이면 NULL) */
#endif
} Conn;
static Conn CN[NET_MAX];
static long long msNow(void) {   /* 단조 시계 (ms) — 핑 재기 */
#ifdef _WIN32
    return (long long)GetTickCount64();
#else
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}
static pthread_mutex_t MU = PTHREAD_MUTEX_INITIALIZER;
static int GEN;

static char *sdup(const char *s) { size_t n = strlen(s ? s : ""); char *r = malloc(n + 1); memcpy(r, s ? s : "", n); r[n] = 0; return r; }
static int slotCount(int acc) {   /* MU 를 잡은 채로 — acc: 0 클라이언트 · 1 받은 접속 · 2 서버 */
    int n = 0;
    for (int i = 0; i < NET_MAX; i++) if (CN[i].kind) { int a = CN[i].kind == K_SRV ? 2 : CN[i].kind == K_REQ || CN[i].srv ? 1 : 0; n += a == acc; }
    return n;
}
static Conn *slotNew(int kind) {   /* MU 를 잡은 채로 */
    for (int i = 0; i < NET_MAX; i++) if (!CN[i].kind) {
        Conn *c = &CN[i]; memset(c, 0, sizeof *c); c->kind = kind; c->id = i + 1 + (++GEN % 30000) * NET_MAX; c->status = -1; c->sk = -1;
#ifndef _WIN32
        c->fd = -1;
#endif
        return c;
    }
    return NULL;
}
static Conn *slotOf(int id, int kind) { if (id <= 0) return NULL; Conn *c = &CN[(id - 1) % NET_MAX]; return c->kind == kind && c->id == id && !c->released ? c : NULL; }
static void msgFree(Msg *m) { while (m) { Msg *n = m->next; free(m->b); free(m); m = n; } }
static void slotFree(Conn *c) {   /* MU 를 잡은 채로 */
    free(c->proto); c->proto = NULL; free(c->cors); free(c->lat); free(c->tlsA); if (c->tlsB) { memset(c->tlsB, 0, strlen(c->tlsB)); free(c->tlsB); } free(c->body); free(c->method); free(c->url); free(c->headers); free(c->req); free(c->rhead); free(c->rbody);
    msgFree(c->head); msgFree(c->oh);
    memset(c, 0, sizeof *c);
}
static int grow(unsigned char **b, int *n, int *cap, const unsigned char *p, int k) {
    if (*n + k > NET_CAP) return 0;
    if (*n + k + 1 > *cap) { *cap = (*n + k + 1) * 2; *b = realloc(*b, *cap); }
    memcpy(*b + *n, p, k); *n += k; (*b)[*n] = 0; return 1;
}
static long long pongAt(const unsigned char *b, int n) {   /* {"t":"pong","v":보낸 시각} 이면 그 시각 · 아니면 -1 (zer.ping) */
    if (n < 14 || n > 120) return -1;
    char s[128]; memcpy(s, b, n); s[n] = 0;
    const char *t = strstr(s, "\"t\""); if (!t) return -1;   /* 종류가 pong 일 때만 ("t":"pong") — 이름이 pong 인 알림 ({"t":"ev","name":"pong"}) 은 그대로 */
    t += 3; while (*t == ' ') t++; if (*t != ':') return -1; t++; while (*t == ' ') t++;
    if (strncmp(t, "\"pong\"", 6)) return -1;
    char *v = strstr(s, "\"v\""); if (!v) return -1; v = strchr(v + 3, ':'); if (!v) return -1;
    return atoll(v + 1);
}
static void wsPush(Conn *c, unsigned char *b, int n) {   /* b 는 넘겨받음 */
    if (!c->srv) {   /* 클라이언트 (zer.connect): zer.ping 의 pong 은 받은 그 자리에서 잼 (게임이 꺼낼 때까지 기다린 시간이 들지 않게) · 큐에 넣지 않음 */
        long long ts = pongAt(b, n);
        if (ts >= 0) { long long d = msNow() - ts; pthread_mutex_lock(&MU); if (d >= 0 && d < 600000) c->rtt = (int)d; pthread_mutex_unlock(&MU); free(b); return; }
    }
    pthread_mutex_lock(&MU);
    if (c->released || c->qbytes + n > NET_CAP) { free(b); pthread_mutex_unlock(&MU); return; }
    Msg *m = malloc(sizeof *m); m->b = b; m->n = n; m->shut = 0; m->next = NULL;
    if (c->tail) c->tail->next = m; else c->head = m;
    c->tail = m; c->qbytes += n;
    pthread_mutex_unlock(&MU);
}
static int startsWith(const char *s, const char *p) { return !strncmp(s, p, strlen(p)); }

/* ================= 전송 ================= */
#ifdef _WIN32
static HINTERNET SES;
static HINTERNET ses(void) { if (!SES) { SES = WinHttpOpen(L"jdh-game", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0); if (SES) WinHttpSetTimeouts(SES, 15000, 15000, 30000, 30000); } return SES; }
/* 주소 → 연결 · 요청 (ws · wss 는 http · https 로 바꿔 엶) */
static HINTERNET openReq(const char *url, const char *method, HINTERNET *hc) {
    char fixed[4096];
    if (startsWith(url, "wss://")) snprintf(fixed, sizeof fixed, "https://%s", url + 6);
    else if (startsWith(url, "ws://")) snprintf(fixed, sizeof fixed, "http://%s", url + 5);
    else snprintf(fixed, sizeof fixed, "%s", url);
    static const int W = 4096; wchar_t *wurl = malloc(sizeof(wchar_t) * W), *host = malloc(sizeof(wchar_t) * 512), *path = malloc(sizeof(wchar_t) * W * 2), *extra = malloc(sizeof(wchar_t) * W), wm[16];
    HINTERNET r = NULL; *hc = NULL;
    if (MultiByteToWideChar(CP_UTF8, 0, fixed, -1, wurl, W) && MultiByteToWideChar(CP_UTF8, 0, method, -1, wm, 16)) {
        URL_COMPONENTS uc; memset(&uc, 0, sizeof uc); uc.dwStructSize = sizeof uc;
        uc.lpszHostName = host; uc.dwHostNameLength = 512; uc.lpszUrlPath = path; uc.dwUrlPathLength = W; uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = W;
        if (WinHttpCrackUrl(wurl, 0, 0, &uc) && ses()) {
            wcsncat(path, extra, W - 1);
            *hc = WinHttpConnect(ses(), host, uc.nPort, 0);
            if (*hc) r = WinHttpOpenRequest(*hc, wm, *path ? path : L"/", NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
            if (!r && *hc) { WinHttpCloseHandle(*hc); *hc = NULL; }
        }
    }
    free(wurl); free(host); free(path); free(extra);
    return r;
}
static wchar_t *wideHeaders(const char *h) {   /* "이름: 값\n…" → "이름: 값\r\n…" */
    if (!h || !*h) return NULL;
    size_t n = strlen(h); char *t = malloc(n * 2 + 3), *w = t;
    for (const char *p = h; *p; p++) { if (*p == '\r') continue; if (*p == '\n') { *w++ = '\r'; *w++ = '\n'; } else *w++ = *p; }
    if (w > t && w[-1] != '\n') { *w++ = '\r'; *w++ = '\n'; }
    *w = 0;
    int k = MultiByteToWideChar(CP_UTF8, 0, t, -1, NULL, 0); wchar_t *o = malloc(sizeof(wchar_t) * (k + 1));
    MultiByteToWideChar(CP_UTF8, 0, t, -1, o, k); free(t); return o;
}
static void httpRun(Conn *c, int *status, unsigned char **body, int *blen) {
    HINTERNET hc, r = openReq(c->url, c->method, &hc); if (!r) return;
    wchar_t *wh = wideHeaders(c->headers);
    if (WinHttpSendRequest(r, wh ? wh : WINHTTP_NO_ADDITIONAL_HEADERS, wh ? (DWORD)-1L : 0, c->reqn ? c->req : WINHTTP_NO_REQUEST_DATA, (DWORD)c->reqn, (DWORD)c->reqn, 0) && WinHttpReceiveResponse(r, NULL)) {
        DWORD st = 0, sz = sizeof st; int cap = 0, ok = 1;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st, &sz, WINHTTP_NO_HEADER_INDEX);
        unsigned char *buf = malloc(65536);
        for (;;) { DWORD got = 0; if (!WinHttpReadData(r, buf, 65536, &got)) { ok = 0; break; } if (!got) break; if (!grow(body, blen, &cap, buf, (int)got)) { ok = 0; break; } }
        free(buf);
        if (ok) *status = (int)st; else { free(*body); *body = NULL; *blen = 0; }
    }
    free(wh); WinHttpCloseHandle(r); WinHttpCloseHandle(hc);
}
static int wsConnect(Conn *c) {
    HINTERNET hc, r = openReq(c->url, "GET", &hc); if (!r) return 0;
    HINTERNET ws = NULL;
    wchar_t ph[160] = L""; if (c->proto && *c->proto) { _snwprintf(ph, 159, L"Sec-WebSocket-Protocol: %hs", c->proto); ph[159] = 0; }
    if (WinHttpSetOption(r, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, NULL, 0) && WinHttpSendRequest(r, ph[0] ? ph : WINHTTP_NO_ADDITIONAL_HEADERS, ph[0] ? (DWORD)-1L : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, NULL))
        ws = WinHttpWebSocketCompleteUpgrade(r, 0);
    WinHttpCloseHandle(r);
    if (!ws) { WinHttpCloseHandle(hc); return 0; }
    { DWORD inf = 0xFFFFFFFF; WinHttpSetOption(ws, WINHTTP_OPTION_RECEIVE_TIMEOUT, &inf, sizeof inf); }   /* 메시지는 언제 올지 모름 */
    pthread_mutex_lock(&MU); c->h = ws; c->hc = hc; pthread_mutex_unlock(&MU);
    return 1;
}
static void wsLoop(Conn *c) {
    unsigned char *buf = malloc(65536), *acc = NULL; int an = 0, cap = 0;
    for (;;) {
        DWORD got = 0; WINHTTP_WEB_SOCKET_BUFFER_TYPE ty;
        if (WinHttpWebSocketReceive(c->h, buf, 65536, &got, &ty) != NO_ERROR || ty == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) break;
        if (!grow(&acc, &an, &cap, buf, (int)got)) break;
        if (ty == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE || ty == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) { wsPush(c, acc ? acc : calloc(1, 1), an); acc = NULL; an = 0; cap = 0; }
    }
    free(buf); free(acc);
    pthread_mutex_lock(&MU); HINTERNET h = c->h, hc = c->hc; c->h = NULL; c->hc = NULL; pthread_mutex_unlock(&MU);
    if (h) WinHttpCloseHandle(h);
    if (hc) WinHttpCloseHandle(hc);
}
static int wsSendRaw(Conn *c, const void *d, int n, int text) {   /* MU 를 잡은 채로 */
    return c->h && WinHttpWebSocketSend(c->h, text ? WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE : WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE, (PVOID)d, (DWORD)n) == NO_ERROR;
}
static void wsShut(Conn *c) { if (c->h) WinHttpWebSocketShutdown(c->h, 1000, NULL, 0); }   /* MU 를 잡은 채로 — 받는 쪽이 닫힘을 받고 끝남 */
#else
/* ---- 소켓 (http · ws) + OpenSSL (https · wss) ---- */
#include "ossl.h"
static int sendAll(int fd, const void *b, size_t n);
static int cxSend(int fd, Ts *t, const void *b, size_t n) { return t ? tsWrite(t, b, n) : sendAll(fd, b, n); }
static int cxRecv(int fd, Ts *t, void *b, int n) { return t ? tsRead(t, b, n) : (int)recv(fd, b, (size_t)n, 0); }
static int cxRecvN(int fd, Ts *t, void *b, size_t n) { char *p = b; while (n) { int k = cxRecv(fd, t, p, (int)(n > (1u << 30) ? (1u << 30) : n)); if (k <= 0) return 0; p += k; n -= (size_t)k; } return 1; }
/* url 이 scheme (평문) 또는 sscheme (TLS) 로 시작하면 연결 · *tls = TLS 인지 · name = 인증서를 확인할 이름 (포트 · [] 뺌) */
static int dial(const char *url, const char *scheme, const char *sscheme, int *tls, char *host, size_t hn, char *path, size_t pn, char *name, size_t nn) {
    *tls = startsWith(url, sscheme); if (!*tls && !startsWith(url, scheme)) return -1;
    const char *p = url + strlen(*tls ? sscheme : scheme), *sl = strchr(p, '/'); size_t L = sl ? (size_t)(sl - p) : strlen(p);
    if (L >= hn || L >= nn) return -1;
    for (const char *q = url; *q; q++) if ((unsigned char)*q < 0x20) return -1;   /* 주소에 섞인 줄 바꿈으로 다른 머리를 끼워 넣지 못하게 (Windows 의 WinHTTP 도 받지 않음) */
    memcpy(host, p, L); host[L] = 0;
    { size_t w = 0; for (const char *q = sl ? sl : "/"; *q && w + 4 < pn; q++) { if (*q == ' ') { memcpy(path + w, "%20", 3); w += 3; } else path[w++] = *q; } path[w] = 0; }   /* 빈칸은 %20 (WinHTTP 와 같음) */
    snprintf(name, nn, "%s", host); const char *port = *tls ? "443" : "80";
    if (name[0] == '[') { char *e = strchr(name, ']'); if (!e) return -1; if (e[1] == ':') port = e + 2; *e = 0; memmove(name, name + 1, strlen(name)); }   /* [IPv6]:포트 */
    else { char *co = strrchr(name, ':'); if (co) { *co = 0; port = co + 1; } }
    struct addrinfo hints, *ai = NULL; memset(&hints, 0, sizeof hints); hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(name, port, &hints, &ai) || !ai) return -1;
    int fd = -1;
    for (struct addrinfo *a = ai; a && fd < 0; a = a->ai_next) {   /* 주소를 차례로 (localhost = ::1 먼저인데 서버는 IPv4 만 여는 경우 등) */
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd >= 0 && connect(fd, a->ai_addr, a->ai_addrlen)) { close(fd); fd = -1; }
    }
    if (fd >= 0) { int one = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); }   /* 머리 · 본문을 따로 보내도 Nagle 로 늦지 않게 (zer.ping) */
    freeaddrinfo(ai); return fd;
}
static int sendAll(int fd, const void *b, size_t n) { const char *p = b; while (n) { ssize_t k = send(fd, p, n, MSG_NOSIGNAL); if (k <= 0) return 0; p += k; n -= (size_t)k; } return 1; }
static int recvN(int fd, void *b, size_t n) { char *p = b; while (n) { ssize_t k = recv(fd, p, n, 0); if (k <= 0) return 0; p += k; n -= (size_t)k; } return 1; }
/* 답 읽기: 머리가 말한 길이와 실제 본문을 맞춰 봄 — 덜 왔거나 길이를 두 가지로 말하면 실패 (0) · 더 왔으면 말한 만큼만 · chunked 는 풀어서 */
static int hdrGet(const char *h, const char *name, char *out, size_t n);
static long long hdrLength(const char *hd);
static int lowEq(const char *a, const char *b, size_t n);
static void hdrPut(char **w, const char *uh);
static int httpAnswer(const char *method, unsigned char *all, int an, int *status, unsigned char **body, int *blen) {
    char *a = (char *)all; int at = 0, st = 0; char *hd = NULL;
    for (;;) {
        char *sep = strstr(a + at, "\r\n\r\n"); if (!sep || strncmp(a + at, "HTTP/1.", 7) || sscanf(a + at, "HTTP/%*s %d", &st) != 1 || st < 100 || st > 999) return 0;
        free(hd); char *l1 = strstr(a + at, "\r\n"); size_t L = l1 < sep ? (size_t)(sep - l1 - 2) : 0; hd = malloc(L + 1); size_t w = 0;
        for (size_t i = 0; i < L; i++) if (l1[2 + i] != '\r') hd[w++] = l1[2 + i];
        hd[w] = 0; at = (int)(sep + 4 - a);
        if (st >= 200) break;   /* 100 · 103 = 아직 진짜 답이 아님 */
    }
    char te[64] = ""; hdrGet(hd, "transfer-encoding", te, sizeof te); long long len = hdrLength(hd); free(hd);
    int have = an - at, none = !strcmp(method, "HEAD") || st == 204 || st == 304; unsigned char *b = malloc((size_t)have + 1); int n = 0, ok = 1;
    if (none) ;
    else if (*te) {
        if (strlen(te) != 7 || !lowEq(te, "chunked", 7)) ok = 0;
        for (int p = at; ok; ) {
            long long k = 0; int dg = 0; char c;
            while (p < an && dg < 9 && (c = a[p], (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) { k = k * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10); p++; dg++; }
            while (p < an && a[p] != '\n') p++;   /* 덧붙임 (;…) 은 버림 */
            if (!dg || dg > 8 || p >= an) { ok = 0; break; }
            p++; if (!k) break;
            if (k > an - p - 2 || a[p + k] != '\r' || a[p + k + 1] != '\n') { ok = 0; break; }
            memcpy(b + n, a + p, (size_t)k); n += (int)k; p += (int)k + 2;
        }
    } else if (len == -2 || len > have) ok = 0;
    else { n = len >= 0 ? (int)len : have; memcpy(b, a + at, (size_t)n); }
    if (!ok) { free(b); return 0; }
    b[n] = 0; *body = b; *blen = n; *status = st; return 1;
}
static void httpRun(Conn *c, int *status, unsigned char **body, int *blen) {
    char host[256], path[2048], name[256]; int tls; int fd = dial(c->url, "http://", "https://", &tls, host, sizeof host, path, sizeof path, name, sizeof name); if (fd < 0) return;
    struct timeval tv = {30, 0}; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    Ts *t = NULL; if (tls && !(t = tsConnect(fd, name))) { close(fd); return; }   /* 인증서가 맞지 않거나 OpenSSL 이 없음 */
    size_t hl = strlen(c->headers ? c->headers : ""); char *head = malloc(strlen(path) + hl * 2 + 512), *w = head;
    w += sprintf(w, "%s %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\nContent-Length: %d\r\n", c->method, path, host, c->reqn);
    hdrPut(&w, c->headers ? c->headers : "");   /* 길이 · 연결 머리는 위에서 붙인 것만 */
    *w++ = '\r'; *w++ = '\n';
    unsigned char *all = NULL; int an = 0, cap = 0, ok = cxSend(fd, t, head, (size_t)(w - head)) && (!c->reqn || cxSend(fd, t, c->req, (size_t)c->reqn));
    free(head);
    unsigned char *buf = malloc(65536);
    while (ok) { int k = cxRecv(fd, t, buf, 65536); if (k < 0) ok = 0; if (k <= 0) break; if (!grow(&all, &an, &cap, buf, k)) ok = 0; }
    free(buf); tsEnd(t); close(fd);
    if (ok && all) httpAnswer(c->method, all, an, status, body, blen);
    free(all);
}
static int wsConnect(Conn *c) {
    char host[256], path[2048], name[256]; int tls; int fd = dial(c->url, "ws://", "wss://", &tls, host, sizeof host, path, sizeof path, name, sizeof name); if (fd < 0) return 0;
    Ts *t = NULL;
    if (tls) { struct timeval tv = {15, 0}; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); t = tsConnect(fd, name); if (!t) { close(fd); return 0; } }
    char req[3200]; int n = snprintf(req, sizeof req, "GET %s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n%s%s%s\r\n", path, host,
        c->proto && *c->proto ? "Sec-WebSocket-Protocol: " : "", c->proto && *c->proto ? c->proto : "", c->proto && *c->proto ? "\r\n" : "");
    char resp[4096]; int rn = 0, ok = cxSend(fd, t, req, (size_t)n);
    while (ok && rn < (int)sizeof resp - 1) { if (!cxRecvN(fd, t, resp + rn, 1)) { ok = 0; break; } rn++; resp[rn] = 0; if (rn >= 4 && !strcmp(resp + rn - 4, "\r\n\r\n")) break; }
    char acc[64] = ""; hdrGet(resp, "sec-websocket-accept", acc, sizeof acc); { size_t L = strlen(acc); if (L && acc[L - 1] == '\r') acc[L - 1] = 0; }
    if (!ok || strncmp(resp, "HTTP/1.1 101", 12) || strcmp(acc, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=")) {   /* 정말 WebSocket 서버인지 (위 열쇠의 답) */ tsEnd(t); close(fd); return 0; }
    if (t) { struct timeval tv = {0, 0}; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); }   /* 열린 뒤에는 끝없이 기다림 (평문과 같게) */
    pthread_mutex_lock(&MU); c->fd = fd; c->ts = t; pthread_mutex_unlock(&MU);
    return 1;
}
static int wsFrame(int fd, Ts *t, int op, const void *d, int n) {   /* 보내는 쪽은 가림 (mask) */
    unsigned char h[14]; int k = 0; h[k++] = (unsigned char)(0x80 | op);
    if (n < 126) h[k++] = (unsigned char)(0x80 | n); else if (n < 65536) { h[k++] = 0x80 | 126; h[k++] = (unsigned char)(n >> 8); h[k++] = (unsigned char)n; }
    else { h[k++] = 0x80 | 127; for (int i = 7; i >= 0; i--) h[k++] = (unsigned char)(((unsigned long long)n >> (8 * i)) & 255); }
    unsigned char mk[4] = {0x12, 0x34, 0x56, 0x78}; memcpy(h + k, mk, 4); k += 4;
    unsigned char *m = malloc(n ? n : 1); for (int i = 0; i < n; i++) m[i] = ((const unsigned char *)d)[i] ^ mk[i & 3];
    int ok = cxSend(fd, t, h, (size_t)k) && (!n || cxSend(fd, t, m, (size_t)n)); free(m); return ok;
}
static void wsLoop(Conn *c) {
    int fd = c->fd; Ts *t = c->ts; unsigned char *acc = NULL; int an = 0, cap = 0;
#define recvN(f, b, n) cxRecvN(f, t, b, n)
    for (;;) {
        unsigned char h[2]; if (!recvN(fd, h, 2)) break;
        int op = h[0] & 15, fin = h[0] & 0x80, masked = h[1] & 0x80; unsigned long long len = h[1] & 127;
        if (len == 126) { unsigned char e[2]; if (!recvN(fd, e, 2)) break; len = (unsigned long long)e[0] << 8 | e[1]; }
        else if (len == 127) { unsigned char e[8]; if (!recvN(fd, e, 8)) break; len = 0; for (int i = 0; i < 8; i++) len = len << 8 | e[i]; }
        unsigned char mk[4] = {0, 0, 0, 0}; if (masked && !recvN(fd, mk, 4)) break;
        if (len > NET_CAP) break;
        unsigned char *p = malloc(len ? (size_t)len : 1); if (len && !recvN(fd, p, (size_t)len)) { free(p); break; }
        if (masked) for (unsigned long long i = 0; i < len; i++) p[i] ^= mk[i & 3];
        if (op == 8) { free(p); break; }
        if (op == 9) { pthread_mutex_lock(&MU); if (c->fd >= 0) wsFrame(fd, t, 10, p, (int)len); pthread_mutex_unlock(&MU); free(p); continue; }
        if (op == 10) { free(p); continue; }
        int okg = grow(&acc, &an, &cap, p, (int)len); free(p); if (!okg) break;
        if (fin) { wsPush(c, acc ? acc : calloc(1, 1), an); acc = NULL; an = 0; cap = 0; }
    }
#undef recvN
    free(acc);
    pthread_mutex_lock(&MU); c->fd = -1; c->ts = NULL; pthread_mutex_unlock(&MU);
    tsEnd(t); close(fd);
}
static int wsSendRaw(Conn *c, const void *d, int n, int text) { return c->fd >= 0 && wsFrame(c->fd, c->ts, text ? 1 : 2, d, n); }
static void wsShut(Conn *c) { if (c->fd >= 0) { wsFrame(c->fd, c->ts, 8, "\x03\xe8", 2); shutdown(c->fd, SHUT_RDWR); } }
#endif

/* ================= 스레드 ================= */
static void *httpThread(void *a) {
    Conn *c = a; int st = 0, blen = 0; unsigned char *body = NULL;
    httpRun(c, &st, &body, &blen);
    pthread_mutex_lock(&MU);
    c->running = 0;
    if (c->released) { free(body); slotFree(c); } else { c->body = body; c->blen = blen; c->status = st; }
    pthread_mutex_unlock(&MU);
    return NULL;
}
static void *wsThread(void *a) {
    Conn *c = a; int ok = wsConnect(c);
    pthread_mutex_lock(&MU); c->wstate = ok ? 1 : -1; int rel = c->released; pthread_mutex_unlock(&MU);
    if (ok) {
        if (rel) { pthread_mutex_lock(&MU); wsShut(c); pthread_mutex_unlock(&MU); }
        wsLoop(c);
    }
    pthread_mutex_lock(&MU);
    c->running = 0; if (c->wstate == 1) c->wstate = 2;
    if (c->released) slotFree(c);
    pthread_mutex_unlock(&MU);
    return NULL;
}
static int spawn(void *(*fn)(void *), Conn *c) {
    pthread_t t; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    c->running = 1; int r = pthread_create(&t, &at, fn, c); pthread_attr_destroy(&at); return !r;
}

/* ================= 서버 (jdh_srv_* · 소켓 — Windows 와 그 밖이 같은 코드) ================= */
#ifdef _WIN32
typedef SOCKET sk_t;
#define SK_BAD INVALID_SOCKET
#define skClose closesocket
#define SK_NOSIG 0
typedef int sklen_t;
static int skInit(void) { static int ok; if (!ok) { WSADATA w; ok = WSAStartup(MAKEWORD(2, 2), &w) == 0; } return ok; }
static void skTimeout(sk_t s, int ms) { DWORD t = (DWORD)ms; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof t); }
static void skSndTimeout(sk_t s, int ms) { DWORD t = (DWORD)ms; setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&t, sizeof t); }
static int skTimedOut(void) { int e = WSAGetLastError(); return e == WSAETIMEDOUT || e == WSAEWOULDBLOCK; }
static void skSleep(int ms) { Sleep((DWORD)ms); }
#else
typedef int sk_t;
#define SK_BAD (-1)
#define skClose close
#define SK_NOSIG MSG_NOSIGNAL
typedef socklen_t sklen_t;
static int skInit(void) { return 1; }
static void skTimeout(sk_t s, int ms) { struct timeval t = {ms / 1000, (ms % 1000) * 1000}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); }
static void skSndTimeout(sk_t s, int ms) { struct timeval t = {ms / 1000, (ms % 1000) * 1000}; setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t); }
static int skTimedOut(void) { return errno == EAGAIN || errno == EWOULDBLOCK; }
static void skSleep(int ms) { struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000L}; nanosleep(&t, NULL); }
#endif
static pthread_cond_t CV = PTHREAD_COND_INITIALIZER;
static unsigned SEQ;
static int skSend(sk_t s, const void *b, size_t n) { const char *p = b; while (n) { int k = send(s, p, (int)(n > (1u << 30) ? (1u << 30) : n), SK_NOSIG); if (k <= 0) return 0; p += k; n -= (size_t)k; } return 1; }
/* ---- 연결 하나의 입출력: 평문 소켓 또는 TLS (https · wss — Windows 의 SChannel) ---- */
typedef struct TCred TCred;
typedef struct Tls Tls;
typedef struct { sk_t s; Tls *t; const unsigned char *pre; int pn; } Io;   /* pre: 먼저 내줄 바이트 (WebSocket 악수와 같이 온 첫 틀) */
#ifdef _WIN32
/* 서버의 인증서 (.pfx 를 읽은 것) — 그 서버와 연결들이 나눠 씀 (ref) */
struct TCred { CredHandle h; HCERTSTORE st; PCCERT_CONTEXT cert; int ref; };
/* e = 받은 암호문 (en 바이트) · p = 풀어 둔 평문 (poff 부터 pn 까지) */
struct Tls { CtxtHandle ctx; TCred *cr; SecPkgContext_StreamSizes sz; unsigned char *e, *p; int en, ecap, pn, poff, pcap; };
#define TLS_ASC (ASC_REQ_SEQUENCE_DETECT | ASC_REQ_REPLAY_DETECT | ASC_REQ_CONFIDENTIALITY | ASC_REQ_EXTENDED_ERROR | ASC_REQ_ALLOCATE_MEMORY | ASC_REQ_STREAM)
/* .pfx 를 가져올 때 개인 키가 이 사용자의 키 저장소에 들어감 (SChannel 이 쓰려면 저장해야 함) — 서버를 닫을 때 지움 */
static void credKeyDelete(PCCERT_CONTEXT c) {
    DWORD n = 0; if (!CertGetCertificateContextProperty(c, CERT_KEY_PROV_INFO_PROP_ID, NULL, &n) || !n) return;
    CRYPT_KEY_PROV_INFO *ki = malloc(n);
    if (CertGetCertificateContextProperty(c, CERT_KEY_PROV_INFO_PROP_ID, ki, &n)) {
        if (ki->dwProvType == 0) {   /* CNG */
            NCRYPT_PROV_HANDLE pv; NCRYPT_KEY_HANDLE k;
            if (NCryptOpenStorageProvider(&pv, ki->pwszProvName, 0) == 0) {
                if (NCryptOpenKey(pv, &k, ki->pwszContainerName, 0, ki->dwFlags & NCRYPT_MACHINE_KEY_FLAG) == 0) NCryptDeleteKey(k, 0);
                NCryptFreeObject(pv);
            }
        } else { HCRYPTPROV h; CryptAcquireContextW(&h, ki->pwszContainerName, ki->pwszProvName, ki->dwProvType, CRYPT_DELETEKEYSET | (ki->dwFlags & CRYPT_MACHINE_KEYSET)); }
    }
    free(ki);
}
/* 인증서를 읽지 못한 까닭 (마지막 것 · 오류 메시지에 붙임) */
static char TLS_WHY[200];
static void tlsWhy(const char *step, long code) { snprintf(TLS_WHY, sizeof TLS_WHY, code ? "%s (0x%08lx)" : "%s", step, (unsigned long)code); }
const char *jdh_tls_why(void) { return TLS_WHY[0] ? TLS_WHY : NULL; }
static TCred *credFromStore(HCERTSTORE st);
static TCred *credNew(const unsigned char *pfx, size_t n, const char *pw) {
    wchar_t wp[512]; if (!MultiByteToWideChar(CP_UTF8, 0, pw ? pw : "", -1, wp, 512)) return NULL;
    CRYPT_DATA_BLOB b = {(DWORD)n, (BYTE *)pfx};
    if (!PFXIsPFXBlob(&b)) return NULL;
    HCERTSTORE st = PFXImportCertStore(&b, wp, CRYPT_USER_KEYSET);
    SecureZeroMemory(wp, sizeof wp);
    if (!st) return NULL;
    return credFromStore(st);
}
/* SChannel 자격 증명 (st 안에서 개인 키가 붙은 인증서) — 없으면 st 의 키를 지우고 st 를 닫음 */
static TCred *credFromStore(HCERTSTORE st) {
    PCCERT_CONTEXT c = NULL; TCred *r = NULL;
    while (!r && (c = CertEnumCertificatesInStore(st, c))) {   /* 개인 키가 있는 인증서 (자격 증명을 얻을 수 있는 것) */
        SCHANNEL_CRED sc; memset(&sc, 0, sizeof sc); sc.dwVersion = SCHANNEL_CRED_VERSION; sc.cCreds = 1; sc.paCred = &c; sc.dwFlags = SCH_USE_STRONG_CRYPTO;
        CredHandle h; TimeStamp ts;
        SECURITY_STATUS e = AcquireCredentialsHandleW(NULL, (LPWSTR)UNISP_NAME_W, SECPKG_CRED_INBOUND, NULL, &sc, NULL, NULL, &h, &ts);
        if (e == SEC_E_OK) { r = calloc(1, sizeof *r); r->h = h; r->st = st; r->cert = CertDuplicateCertificateContext(c); r->ref = 1; }
        else tlsWhy("SChannel 이 인증서와 키를 받지 않음", (long)e);
    }
    if (c) CertFreeCertificateContext(c);
    if (!r) {
        for (PCCERT_CONTEXT q = NULL; (q = CertEnumCertificatesInStore(st, q)); ) credKeyDelete(q);
        CertCloseStore(st, 0);
    }
    return r;
}
/* PEM 의 "-----BEGIN <tag>-----" 덩어리를 차례로 (DER · 없으면 NULL) — *at 부터 찾고 다음 자리로 옮김 */
static unsigned char *pemNext(const char *t, size_t n, size_t *at, const char *tag, DWORD *outn) {
    char beg[64]; int bl = snprintf(beg, sizeof beg, "-----BEGIN %s-----", tag);
    for (size_t i = *at; i + (size_t)bl <= n; i++) {
        if (memcmp(t + i, beg, (size_t)bl)) continue;
        char end[64]; int el = snprintf(end, sizeof end, "-----END %s-----", tag);
        size_t j = i + (size_t)bl; while (j + (size_t)el <= n && memcmp(t + j, end, (size_t)el)) j++;
        if (j + (size_t)el > n) return NULL;
        *at = j + (size_t)el;
        DWORD dn = 0; if (!CryptStringToBinaryA(t + i + bl, (DWORD)(j - i - (size_t)bl), CRYPT_STRING_BASE64, NULL, &dn, NULL, NULL) || !dn) return NULL;
        unsigned char *d = malloc(dn); if (!CryptStringToBinaryA(t + i + bl, (DWORD)(j - i - (size_t)bl), CRYPT_STRING_BASE64, d, &dn, NULL, NULL)) { free(d); return NULL; }
        *outn = dn; return d;
    }
    return NULL;
}
static size_t derLen(unsigned char *o, size_t n) {   /* DER 길이 바이트 (o 가 NULL 이면 길이만) */
    if (n < 128) { if (o) o[0] = (unsigned char)n; return 1; }
    int k = n > 0xffffff ? 4 : n > 0xffff ? 3 : n > 0xff ? 2 : 1;
    if (o) { o[0] = (unsigned char)(0x80 | k); for (int i = 0; i < k; i++) o[1 + i] = (unsigned char)(n >> (8 * (k - 1 - i))); }
    return (size_t)k + 1;
}
/* RSA PRIVATE KEY (PKCS#1) → PKCS#8 (PrivateKeyInfo: 판 0 · rsaEncryption · 키) */
static unsigned char *pkcs1to8(const unsigned char *k, DWORD kn, DWORD *outn) {
    static const unsigned char head[] = {0x02, 0x01, 0x00, 0x30, 0x0d, 0x06, 0x09, 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x01, 0x05, 0x00};
    size_t os = 1 + derLen(NULL, kn) + kn, body = sizeof head + os, tot = 1 + derLen(NULL, body) + body;
    unsigned char *o = malloc(tot), *p = o;
    *p++ = 0x30; p += derLen(p, body); memcpy(p, head, sizeof head); p += sizeof head;
    *p++ = 0x04; p += derLen(p, kn); memcpy(p, k, kn);
    *outn = (DWORD)tot; return o;
}
/* 개인 키가 인증서의 공개 키와 짝인지 (SChannel 은 자격 증명을 만들 때 보지 않음 — 다시 읽을 때 틀린 짝으로 바꾸지 않게) · 모르는 알고리즘은 1 */
static int keyMatches(NCRYPT_KEY_HANDLE hk, PCCERT_CONTEXT leaf) {
    CERT_PUBLIC_KEY_INFO *pi = &leaf->pCertInfo->SubjectPublicKeyInfo; DWORD xn = 0; int ok = 0;
    if (NCryptExportKey(hk, 0, BCRYPT_PUBLIC_KEY_BLOB, NULL, NULL, 0, &xn, 0) != 0 || xn < 8) return 0;
    unsigned char *x = malloc(xn); if (NCryptExportKey(hk, 0, BCRYPT_PUBLIC_KEY_BLOB, NULL, x, xn, &xn, 0) != 0) { free(x); return 0; }
    if (!strcmp(pi->Algorithm.pszObjId, szOID_RSA_RSA)) {   /* BCRYPT_RSAKEY_BLOB — 맨 앞 Magic 만 빼고 같아야 함 */
        BYTE *y = NULL; DWORD yn = 0;
        if (CryptDecodeObjectEx(X509_ASN_ENCODING, CNG_RSA_PUBLIC_KEY_BLOB, pi->PublicKey.pbData, pi->PublicKey.cbData, CRYPT_DECODE_ALLOC_FLAG, NULL, &y, &yn)) { ok = yn == xn && !memcmp(x + 4, y + 4, xn - 4); LocalFree(y); }
    } else if (!strcmp(pi->Algorithm.pszObjId, szOID_ECC_PUBLIC_KEY)) {   /* 인증서 = 04 · X · Y · BCRYPT_ECCKEY_BLOB = Magic · cbKey · X · Y */
        DWORD cb = *(DWORD *)(x + 4); const BYTE *q = pi->PublicKey.pbData;
        ok = pi->PublicKey.cbData == 1 + 2 * cb && q[0] == 4 && xn >= 8 + 2 * cb && !memcmp(q + 1, x + 8, 2 * cb);
    } else ok = 1;
    free(x); return ok;
}
/* PEM 인증서 (fullchain) + 개인 키 → SChannel — 키는 CNG 저장소에 이름을 붙여 넣음 (SChannel 이 쓰려면 저장해야 함 · 서버를 닫을 때 지움) */
static TCred *credPem(const unsigned char *cert, size_t cn, const unsigned char *key, size_t kn) {
    if (cn > 0x7fffffff || kn > 0x7fffffff) return NULL;
    HCERTSTORE st = CertOpenStore(CERT_STORE_PROV_MEMORY, 0, 0, CERT_STORE_CREATE_NEW_FLAG, NULL); if (!st) return NULL;
    PCCERT_CONTEXT leaf = NULL; size_t at = 0; DWORD dn; unsigned char *d;
    while ((d = pemNext((const char *)cert, cn, &at, "CERTIFICATE", &dn))) {   /* 첫 것 = 서버 인증서 · 나머지 = 중간 인증서 (체인을 보낼 때 씀) */
        PCCERT_CONTEXT x = NULL; CertAddEncodedCertificateToStore(st, X509_ASN_ENCODING, d, dn, CERT_STORE_ADD_ALWAYS, leaf ? NULL : &x); free(d);
        if (!leaf) { if (!x) { tlsWhy("인증서 PEM 을 읽지 못함", (long)GetLastError()); break; } leaf = x; }
    }
    if (!leaf && !TLS_WHY[0]) tlsWhy("인증서 파일에 -----BEGIN CERTIFICATE----- 가 없음", 0);
    at = 0; DWORD p8n = 0; unsigned char *p8 = pemNext((const char *)key, kn, &at, "PRIVATE KEY", &p8n);
    if (!p8) { at = 0; unsigned char *p1 = pemNext((const char *)key, kn, &at, "RSA PRIVATE KEY", &dn); if (p1) { p8 = pkcs1to8(p1, dn, &p8n); SecureZeroMemory(p1, dn); free(p1); } }
    TCred *r = NULL;
    if (leaf && !p8) tlsWhy("개인 키 파일에 -----BEGIN PRIVATE KEY----- (PKCS#8) · RSA PRIVATE KEY 가 없음", 0);
    if (leaf && p8) {
        static volatile LONG seq; wchar_t name[96]; swprintf(name, 96, L"JawBreaker-%lu-%ld-%llu", (unsigned long)GetCurrentProcessId(), InterlockedIncrement(&seq), (unsigned long long)GetTickCount64());
        NCRYPT_PROV_HANDLE pv = 0; NCRYPT_KEY_HANDLE hk = 0; int ok = 0;
        SECURITY_STATUS e = NCryptOpenStorageProvider(&pv, MS_KEY_STORAGE_PROVIDER, 0);
        if (e) tlsWhy("키 저장소 (CNG) 를 열지 못함", (long)e);
        else {
            NCryptBuffer nb = {(ULONG)((wcslen(name) + 1) * sizeof(wchar_t)), NCRYPTBUFFER_PKCS_KEY_NAME, name};
            NCryptBufferDesc bd = {NCRYPTBUFFER_VERSION, 1, &nb};
            e = NCryptImportKey(pv, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, &bd, &hk, p8, p8n, NCRYPT_OVERWRITE_KEY_FLAG | NCRYPT_DO_NOT_FINALIZE_FLAG);
            if (e) tlsWhy("개인 키를 가져오지 못함", (long)e);
            else {
                if ((e = NCryptFinalizeKey(hk, 0))) tlsWhy("개인 키를 저장하지 못함", (long)e);
                else if (!keyMatches(hk, leaf)) tlsWhy("개인 키가 인증서와 짝이 맞지 않음", 0);
                else ok = 1;
                if (!ok) NCryptDeleteKey(hk, 0); else NCryptFreeObject(hk);
            }
            NCryptFreeObject(pv);
        }
        if (ok) {
            CRYPT_KEY_PROV_INFO ki; memset(&ki, 0, sizeof ki); ki.pwszContainerName = name; ki.pwszProvName = (LPWSTR)MS_KEY_STORAGE_PROVIDER; ki.dwProvType = 0; ki.dwKeySpec = 0;   /* CNG 키: 형식 0 · 키 종류 0 (CERT_NCRYPT_KEY_SPEC 는 키를 얻을 때 돌려받는 값 · 여기 넣으면 SChannel 이 SEC_E_UNKNOWN_CREDENTIALS) */
            if (CertSetCertificateContextProperty(leaf, CERT_KEY_PROV_INFO_PROP_ID, 0, &ki)) { CertFreeCertificateContext(leaf); leaf = NULL; r = credFromStore(st); st = NULL; }
            else { tlsWhy("인증서에 키를 붙이지 못함", (long)GetLastError()); credKeyDelete(leaf); }
        }
    }
    if (p8) { SecureZeroMemory(p8, p8n); free(p8); }
    if (leaf) CertFreeCertificateContext(leaf);
    if (st) CertCloseStore(st, 0);
    return r;
}
static void credDrop(TCred *r) {   /* MU 를 잡은 채로 */
    if (!r || --r->ref > 0) return;
    FreeCredentialsHandle(&r->h);
    for (PCCERT_CONTEXT q = NULL; (q = CertEnumCertificatesInStore(r->st, q)); ) credKeyDelete(q);
    CertFreeCertificateContext(r->cert); CertCloseStore(r->st, 0); free(r);
}
static Tls *tlsAccept(sk_t s, TCred *cr) {
    Tls *t = calloc(1, sizeof *t); t->cr = cr; t->ecap = 1 << 17; t->e = malloc((size_t)t->ecap);
    int first = 1, need = 1;
    for (;;) {
        if (need) { if (t->en >= t->ecap) break; int k = recv(s, (char *)t->e + t->en, t->ecap - t->en, 0); if (k <= 0) break; t->en += k; }
        SecBuffer ib[2] = {{(ULONG)t->en, SECBUFFER_TOKEN, t->e}, {0, SECBUFFER_EMPTY, NULL}};
        SecBuffer ob[2] = {{0, SECBUFFER_TOKEN, NULL}, {0, SECBUFFER_ALERT, NULL}};
        SecBufferDesc id = {SECBUFFER_VERSION, 2, ib}, od = {SECBUFFER_VERSION, 2, ob};
        ULONG of = 0; TimeStamp ts;
        SECURITY_STATUS r = AcceptSecurityContext(&cr->h, first ? NULL : &t->ctx, &id, TLS_ASC, 0, &t->ctx, &od, &of, &ts);
        if (r == SEC_E_INCOMPLETE_MESSAGE) { need = 1; continue; }
        if (r == SEC_E_OK || r == SEC_I_CONTINUE_NEEDED) first = 0;
        int sent = 1;
        if (ob[0].cbBuffer && ob[0].pvBuffer) sent = skSend(s, ob[0].pvBuffer, ob[0].cbBuffer);
        if (ob[0].pvBuffer) FreeContextBuffer(ob[0].pvBuffer);
        if (ob[1].pvBuffer) FreeContextBuffer(ob[1].pvBuffer);
        if (!sent || (r != SEC_E_OK && r != SEC_I_CONTINUE_NEEDED)) break;
        if (ib[1].BufferType == SECBUFFER_EXTRA && ib[1].cbBuffer) { memmove(t->e, t->e + t->en - ib[1].cbBuffer, ib[1].cbBuffer); t->en = (int)ib[1].cbBuffer; need = 0; }
        else { t->en = 0; need = 1; }
        if (r == SEC_E_OK) {
            if (QueryContextAttributesW(&t->ctx, SECPKG_ATTR_STREAM_SIZES, &t->sz) != SEC_E_OK) break;
            int want = (int)(t->sz.cbHeader + t->sz.cbMaximumMessage + t->sz.cbTrailer) + 1024;
            if (want > t->ecap) { t->ecap = want; t->e = realloc(t->e, (size_t)want); }
            return t;
        }
    }
    if (!first) DeleteSecurityContext(&t->ctx);
    free(t->e); free(t); return NULL;
}
static int tlsRecv(Io *io, void *out, int n) {   /* 평문을 n 바이트까지 · 0 = 닫힘 · -1 = 오류 */
    Tls *t = io->t;
    for (;;) {
        if (t->pn > t->poff) { int k = t->pn - t->poff < n ? t->pn - t->poff : n; memcpy(out, t->p + t->poff, (size_t)k); t->poff += k; return k; }
        if (t->en) {
            SecBuffer b[4] = {{(ULONG)t->en, SECBUFFER_DATA, t->e}, {0, SECBUFFER_EMPTY, NULL}, {0, SECBUFFER_EMPTY, NULL}, {0, SECBUFFER_EMPTY, NULL}};
            SecBufferDesc d = {SECBUFFER_VERSION, 4, b};
            SECURITY_STATUS r = DecryptMessage(&t->ctx, &d, 0, NULL);
            if (r == SEC_E_OK) {
                int ext = 0;
                for (int i = 0; i < 4; i++) {
                    if (b[i].BufferType == SECBUFFER_DATA && b[i].cbBuffer) {
                        if ((int)b[i].cbBuffer > t->pcap) { t->pcap = (int)b[i].cbBuffer; t->p = realloc(t->p, (size_t)t->pcap); }
                        memcpy(t->p, b[i].pvBuffer, b[i].cbBuffer); t->pn = (int)b[i].cbBuffer; t->poff = 0;
                    }
                    if (b[i].BufferType == SECBUFFER_EXTRA) ext = (int)b[i].cbBuffer;
                }
                if (ext) memmove(t->e, t->e + t->en - ext, (size_t)ext);
                t->en = ext; continue;
            }
            if (r == SEC_I_CONTEXT_EXPIRED) return 0;
            if (r != SEC_E_INCOMPLETE_MESSAGE) return -1;   /* SEC_I_RENEGOTIATE 등은 받지 않음 */
        }
        if (t->en >= t->ecap) return -1;
        int k = recv(io->s, (char *)t->e + t->en, t->ecap - t->en, 0); if (k <= 0) return k < 0 ? -1 : 0;
        t->en += k;
    }
}
static int tlsSend(Io *io, const void *d, size_t n) {
    Tls *t = io->t; const unsigned char *p = d; unsigned char *buf = malloc(t->sz.cbHeader + t->sz.cbMaximumMessage + t->sz.cbTrailer);
    int ok = 1;
    while (ok && n) {
        ULONG k = n > t->sz.cbMaximumMessage ? t->sz.cbMaximumMessage : (ULONG)n;
        memcpy(buf + t->sz.cbHeader, p, k);
        SecBuffer b[4] = {{t->sz.cbHeader, SECBUFFER_STREAM_HEADER, buf}, {k, SECBUFFER_DATA, buf + t->sz.cbHeader}, {t->sz.cbTrailer, SECBUFFER_STREAM_TRAILER, buf + t->sz.cbHeader + k}, {0, SECBUFFER_EMPTY, NULL}};
        SecBufferDesc dd = {SECBUFFER_VERSION, 4, b};
        ok = EncryptMessage(&t->ctx, 0, &dd, 0) == SEC_E_OK && skSend(io->s, buf, b[0].cbBuffer + b[1].cbBuffer + b[2].cbBuffer);
        p += k; n -= k;
    }
    free(buf); return ok;
}
static void tlsEnd(Io *io) {   /* close_notify 를 보내고 정리 */
    Tls *t = io->t; if (!t) return;
    DWORD tok = SCHANNEL_SHUTDOWN; SecBuffer tb = {sizeof tok, SECBUFFER_TOKEN, &tok}; SecBufferDesc td = {SECBUFFER_VERSION, 1, &tb};
    if (ApplyControlToken(&t->ctx, &td) == SEC_E_OK) {
        SecBuffer ob = {0, SECBUFFER_TOKEN, NULL}; SecBufferDesc od = {SECBUFFER_VERSION, 1, &ob}; ULONG of; TimeStamp ts;
        SECURITY_STATUS r = AcceptSecurityContext(&t->cr->h, &t->ctx, NULL, TLS_ASC, 0, NULL, &od, &of, &ts);
        if ((r == SEC_E_OK || r == SEC_I_CONTINUE_NEEDED) && ob.pvBuffer && ob.cbBuffer) skSend(io->s, ob.pvBuffer, ob.cbBuffer);
        if (ob.pvBuffer) FreeContextBuffer(ob.pvBuffer);
    }
    DeleteSecurityContext(&t->ctx);
    pthread_mutex_lock(&MU); credDrop(t->cr); pthread_mutex_unlock(&MU);
    free(t->e); free(t->p); free(t); io->t = NULL;
}
#else
/* 리눅스: OpenSSL (ossl.h) — TCred = .pfx 로 만든 SSL_CTX (서버와 연결들이 나눠 씀) · Tls = Ts */
struct TCred { void *ctx; int ref; };
struct Tls { Ts t; };
static char TLS_WHY[200];
static void tlsWhy(const char *step, long code) { snprintf(TLS_WHY, sizeof TLS_WHY, code ? "%s (0x%08lx)" : "%s", step, (unsigned long)code); }
const char *jdh_tls_why(void) { return TLS_WHY[0] ? TLS_WHY : NULL; }
static TCred *credNew(const unsigned char *pfx, size_t n, const char *pw) {
    void *ctx = tsServerCtx(pfx, n, pw); if (!ctx) return NULL;
    TCred *r = calloc(1, sizeof *r); r->ctx = ctx; r->ref = 1; return r;
}
static TCred *credPem(const unsigned char *cert, size_t cn, const unsigned char *key, size_t kn) {
    void *ctx = tsServerCtxPem(cert, cn, key, kn); if (!ctx) { tlsWhy("OpenSSL 이 인증서 · 개인 키 PEM 을 받지 않음 (형식이 틀렸거나 짝이 맞지 않음)", 0); return NULL; }
    TCred *r = calloc(1, sizeof *r); r->ctx = ctx; r->ref = 1; return r;
}
static void credDrop(TCred *r) { if (!r || --r->ref > 0) return; OS.CTX_free(r->ctx); free(r); }   /* MU 를 잡은 채로 */
static Tls *tlsAccept(sk_t s, TCred *cr) {   /* Ts 를 Tls 로 (첫 자리가 같음) · 연결 (SSL) 이 SSL_CTX 를 따로 붙잡으므로 이 연결 몫의 cr 은 바로 놓음 */
    Tls *t = (Tls *)tsAccept(s, cr->ctx, SRV_DEADLINE * 1000);
    if (t) { pthread_mutex_lock(&MU); credDrop(cr); pthread_mutex_unlock(&MU); }
    return t;
}
static int tlsRecv(Io *io, void *out, int n) { return tsRead(&io->t->t, out, n); }
static int tlsSend(Io *io, const void *d, size_t n) { return tsWrite(&io->t->t, d, n); }
static void tlsEnd(Io *io) { if (io->t) { tsEnd(&io->t->t); io->t = NULL; } }
#endif
static int ioRecv(Io *io, void *b, int n) {
    if (io->pn > 0) { int k = io->pn < n ? io->pn : n; memcpy(b, io->pre, (size_t)k); io->pre += k; io->pn -= k; return k; }
    return io->t ? tlsRecv(io, b, n) : recv(io->s, b, n, 0);
}
static int ioRecvN(Io *io, void *b, size_t n) { char *p = b; while (n) { int k = ioRecv(io, p, (int)(n > (1u << 30) ? (1u << 30) : n)); if (k <= 0) return 0; p += k; n -= (size_t)k; } return 1; }
static int ioSend(Io *io, const void *b, size_t n) { return io->t ? tlsSend(io, b, n) : skSend(io->s, b, n); }
static void ioClose(Io *io) { tlsEnd(io); shutdown(io->s, 2); skClose(io->s); }
static int lowEq(const char *a, const char *b, size_t n) { for (size_t i = 0; i < n; i++) { char x = a[i], y = b[i]; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; } return 1; }
/* "이름: 값\n…" 에서 이름의 값 (대소문자 무시 · 앞뒤 빈칸 뺌) → out */
static int hdrGet(const char *h, const char *name, char *out, size_t n) {
    size_t L = strlen(name);
    for (const char *p = h; p && *p; ) {
        const char *e = strchr(p, '\n'); size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln > L && p[L] == ':' && lowEq(p, name, L)) {
            const char *v = p + L + 1; while (*v == ' ' || *v == '\t') v++;
            size_t vl = (size_t)(p + ln - v); while (vl && (v[vl - 1] == ' ' || v[vl - 1] == '\t')) vl--;
            if (vl >= n) vl = n - 1;
            memcpy(out, v, vl); out[vl] = 0; return 1;
        }
        p = e ? e + 1 : NULL;
    }
    return 0;
}
/* SHA-1 · base64 (WebSocket 악수의 Sec-WebSocket-Accept) */
static void sha1(const unsigned char *m, size_t n, unsigned char out[20]) {
    unsigned h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    size_t tot = ((n + 8) / 64 + 1) * 64; unsigned char *b = calloc(1, tot);
    memcpy(b, m, n); b[n] = 0x80; unsigned long long bits = (unsigned long long)n * 8; for (int i = 0; i < 8; i++) b[tot - 1 - i] = (unsigned char)(bits >> (8 * i));
    for (size_t o = 0; o < tot; o += 64) {
        unsigned w[80];
        for (int i = 0; i < 16; i++) w[i] = (unsigned)b[o + 4 * i] << 24 | (unsigned)b[o + 4 * i + 1] << 16 | (unsigned)b[o + 4 * i + 2] << 8 | b[o + 4 * i + 3];
        for (int i = 16; i < 80; i++) { unsigned x = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]; w[i] = x << 1 | x >> 31; }
        unsigned a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            unsigned f, k;
            if (i < 20) { f = (bb & c) | (~bb & d); k = 0x5A827999; } else if (i < 40) { f = bb ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (bb & c) | (bb & d) | (c & d); k = 0x8F1BBCDC; } else { f = bb ^ c ^ d; k = 0xCA62C1D6; }
            unsigned t = (a << 5 | a >> 27) + f + e + k + w[i]; e = d; d = c; c = bb << 30 | bb >> 2; bb = a; a = t;
        }
        h[0] += a; h[1] += bb; h[2] += c; h[3] += d; h[4] += e;
    }
    free(b);
    for (int i = 0; i < 5; i++) { out[4 * i] = (unsigned char)(h[i] >> 24); out[4 * i + 1] = (unsigned char)(h[i] >> 16); out[4 * i + 2] = (unsigned char)(h[i] >> 8); out[4 * i + 3] = (unsigned char)h[i]; }
}
static void b64(const unsigned char *s, int n, char *o) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int k = 0;
    for (int i = 0; i < n; i += 3) {
        unsigned v = (unsigned)s[i] << 16 | (i + 1 < n ? (unsigned)s[i + 1] << 8 : 0) | (i + 2 < n ? s[i + 2] : 0);
        o[k++] = T[v >> 18 & 63]; o[k++] = T[v >> 12 & 63]; o[k++] = i + 1 < n ? T[v >> 6 & 63] : '='; o[k++] = i + 2 < n ? T[v & 63] : '=';
    }
    o[k] = 0;
}
static const char *reason(int st) {
    switch (st) {
    case 200: return "OK"; case 201: return "Created"; case 202: return "Accepted"; case 204: return "No Content";
    case 301: return "Moved Permanently"; case 302: return "Found"; case 304: return "Not Modified";
    case 400: return "Bad Request"; case 401: return "Unauthorized"; case 403: return "Forbidden"; case 404: return "Not Found";
    case 405: return "Method Not Allowed"; case 411: return "Length Required"; case 413: return "Payload Too Large";
    case 500: return "Internal Server Error"; case 501: return "Not Implemented"; case 503: return "Service Unavailable";
    default: return st < 300 ? "OK" : st < 400 ? "Redirect" : st < 500 ? "Client Error" : "Server Error";
    }
}
/* 답 보내기: 사용자가 준 머리에서 Content-Length · Connection 은 빼고 엔진이 붙임
 *   cx = 엔진이 붙이는 CORS 머리 (corsHdr · 0.10.1) — 사용자가 Access-Control-Allow-Origin 을 직접 주면 cx 는 붙이지 않음 · n = 본문 길이 (HEAD · 304 는 본문 없이 길이만) */
static void hdrPut(char **w, const char *uh) {   /* "이름: 값\n…" → CRLF 줄 (끼워 넣기 · 빈칸 이름 · 엔진이 붙이는 머리는 뺌) */
    for (const char *p = uh; *p; ) {
        const char *e = strchr(p, '\n'); size_t ln = e ? (size_t)(e - p) : strlen(p);
        while (ln && p[ln - 1] == '\r') ln--;
        int skip = !ln || !memchr(p, ':', ln) || (ln >= 15 && lowEq(p, "content-length:", 15)) || (ln >= 11 && lowEq(p, "connection:", 11)) || (ln >= 18 && lowEq(p, "transfer-encoding:", 18)) || (ln >= 5 && lowEq(p, "host:", 5));
        for (size_t i = 0; i < ln && !skip; i++) { unsigned char ch = (unsigned char)p[i]; if ((ch < 32 && ch != '\t') || ch == 127) skip = 1; }   /* CR · LF · NUL 등 = 머리 끼워 넣기 */
        if (!skip) { const char *co = memchr(p, ':', ln); if (co == p) skip = 1; for (const char *q = p; q < co && !skip; q++) if (*q == ' ' || *q == '\t') skip = 1; }   /* 이름에 빈칸 없음 */
        if (!skip) { memcpy(*w, p, ln); *w += ln; *(*w)++ = '\r'; *(*w)++ = '\n'; }
        p = e ? e + 1 : p + strlen(p);
    }
}
static int srvHead(Io *io, int st, const char *uh, const char *cx, long long n) {
    uh = uh ? uh : ""; cx = cx ? cx : ""; char tmp[8];
    if (hdrGet(uh, "access-control-allow-origin", tmp, sizeof tmp)) cx = "";
    char *h = malloc((strlen(uh) + strlen(cx)) * 2 + 256), *w = h;
    w += sprintf(w, "HTTP/1.1 %d %s\r\nContent-Length: %lld\r\nConnection: close\r\n", st, reason(st), n);
    if (!hdrGet(uh, "content-type", tmp, sizeof tmp)) w += sprintf(w, "Content-Type: text/plain; charset=utf-8\r\n");
    hdrPut(&w, cx); hdrPut(&w, uh);
    *w++ = '\r'; *w++ = '\n';
    int ok = ioSend(io, h, (size_t)(w - h));
    free(h); return ok;
}
static void srvReply(Io *io, int st, const char *uh, const char *cx, const unsigned char *body, int n) {
    if (srvHead(io, st, uh, cx, n) && n) ioSend(io, body, (size_t)n);
}
static void srvBye(Io *io, int st, const char *msg) { srvReply(io, st, NULL, NULL, (const unsigned char *)msg, (int)strlen(msg)); ioClose(io); }
/* 서버 쪽 WebSocket 틀 (가리지 않음) — 머리 + 내용을 한 덩어리로 */
static unsigned char *frameMake(int op, const void *d, int n, int *outn) {
    unsigned char h[10]; int k = 0; h[k++] = (unsigned char)(0x80 | op);
    if (n < 126) h[k++] = (unsigned char)n; else if (n < 65536) { h[k++] = 126; h[k++] = (unsigned char)(n >> 8); h[k++] = (unsigned char)n; }
    else { h[k++] = 127; for (int i = 7; i >= 0; i--) h[k++] = (unsigned char)(((unsigned long long)n >> (8 * i)) & 255); }
    unsigned char *b = malloc((size_t)k + (size_t)n + 1); if (!b) return NULL;
    memcpy(b, h, (size_t)k); if (n) memcpy(b + k, d, (size_t)n); *outn = k + n; return b;
}
static pthread_cond_t WCV = PTHREAD_COND_INITIALIZER;   /* 쓰기 스레드를 깨움 */
/* MU 를 잡은 채로 — 큐에 넣기만 (보내기는 쓰기 스레드) · 큐가 16MB 를 넘거나 쓰기가 끝났으면 0 */
static int outPush(Conn *c, int op, const void *d, int n, int shut) {
    if (c->wdead || c->wexit || c->obytes + n > NET_CAP) return 0;
    int fn = 0; unsigned char *b = frameMake(op, d, n, &fn); Msg *m = b ? malloc(sizeof *m) : NULL;
    if (!m) { free(b); return 0; }
    m->b = b; m->n = fn; m->shut = shut; m->next = NULL;
    if (c->ot) c->ot->next = m; else c->oh = m;
    c->ot = m; c->obytes += fn; pthread_cond_broadcast(&WCV); return 1;
}
typedef struct { Conn *c; Io *io; } WArg;
static void *wsWriter(void *a) {
    Conn *c = ((WArg *)a)->c; Io *io = ((WArg *)a)->io;
    pthread_mutex_lock(&MU);
    for (;;) {
        while (!c->oh && !c->wexit) pthread_cond_wait(&WCV, &MU);
        Msg *m = c->oh; if (!m) break;
        c->oh = m->next; if (!c->oh) c->ot = NULL; c->obytes -= m->n;
        pthread_mutex_unlock(&MU);
        int ok = ioSend(io, m->b, (size_t)m->n), sh = m->shut; free(m->b); free(m);   /* 받지 않는 클라이언트면 SO_SNDTIMEO 에서 실패 */
        pthread_mutex_lock(&MU);
        if (!ok || sh) { c->wdead = 1; msgFree(c->oh); c->oh = c->ot = NULL; c->obytes = 0; shutdown(io->s, 2); break; }   /* 읽기 쪽도 깨어나 끝남 */
    }
    pthread_mutex_unlock(&MU);
    return NULL;
}
/* 틀 하나의 나머지를 받음 · 실패 = 끊김 또는 시간 초과 */
static int wsRead(Io *io, void *b, size_t n) { return ioRecvN(io, b, n); }
static void srvWsLoop(Conn *c, Io *io, int limBytes, int limRate) {   /* limBytes: 메시지 최대 · limRate: 초당 틀 수 (0 = 제한 없음) */
    unsigned char *acc = NULL; int an = 0, cap = 0, pinged = 0, inMsg = 0, nsec = 0; time_t sec = 0;
    for (;;) {
        unsigned char h[2];
        int k = ioRecv(io, h, 1);
        if (k <= 0) {   /* 조용함: 한 번은 ping 을 보내 보고, 그래도 조용하면 닫음 (WS_IDLE 두 번) */
            if (k < 0 && skTimedOut() && !pinged) { pthread_mutex_lock(&MU); int ok = outPush(c, 9, "jb", 2, 0); pthread_mutex_unlock(&MU); if (!ok) break; pinged = 1; continue; }
            break;
        }
        pinged = 0;
        if (limRate > 0) {   /* 초당 틀 수를 넘으면 1008 (정책 위반) 으로 닫음 */
            time_t now = time(NULL); if (now != sec) { sec = now; nsec = 0; }
            if (++nsec > limRate) { pthread_mutex_lock(&MU); outPush(c, 8, "\x03\xf0", 2, 1); pthread_mutex_unlock(&MU); break; }
        }
        if (!wsRead(io, h + 1, 1)) break;
        int op = h[0] & 15, fin = h[0] & 0x80, masked = h[1] & 0x80; unsigned long long len = h[1] & 127;
        if (h[0] & 0x70) break;                                  /* RSV (확장 없음) */
        if ((op > 2 && op < 8) || op > 10) break;               /* 없는 opcode */
        if (!masked) break;                                       /* 클라이언트 틀은 반드시 가림 (RFC 6455) */
        if (op >= 8 && (!fin || len > 125)) break;               /* 제어 틀은 조각 없이 125 바이트까지 */
        if (op == 0 && !inMsg) break;                             /* 이을 메시지가 없음 */
        if ((op == 1 || op == 2) && inMsg) break;                 /* 앞 메시지가 안 끝났는데 새 메시지 */
        if (len == 126) { unsigned char e[2]; if (!wsRead(io, e, 2)) break; len = (unsigned long long)e[0] << 8 | e[1]; }
        else if (len == 127) { unsigned char e[8]; if (!wsRead(io, e, 8)) break; len = 0; for (int i = 0; i < 8; i++) len = len << 8 | e[i]; }
        unsigned char mk[4]; if (!wsRead(io, mk, 4)) break;
        if (len > (unsigned long long)limBytes || (op < 8 && (unsigned long long)an + len > (unsigned long long)limBytes)) {   /* 너무 큼: 1009 로 닫음 */
            pthread_mutex_lock(&MU); outPush(c, 8, "\x03\xf1", 2, 1); pthread_mutex_unlock(&MU); break;
        }
        unsigned char *p = malloc(len ? (size_t)len : 1); if (!p) break;
        if (len && !wsRead(io, p, (size_t)len)) { free(p); break; }
        for (unsigned long long i = 0; i < len; i++) p[i] ^= mk[i & 3];
        if (op == 8) { pthread_mutex_lock(&MU); outPush(c, 8, p, len >= 2 ? 2 : 0, 0); pthread_mutex_unlock(&MU); free(p); break; }
        if (op == 9) { pthread_mutex_lock(&MU); int ok = outPush(c, 10, p, (int)len, 0); pthread_mutex_unlock(&MU); free(p); if (!ok) break; continue; }
        if (op == 10) {   /* pong — 우리가 보낸 핑 (8 바이트 = 보낸 시각) 이면 걸린 시간 */
            if (len == 8) { long long ts = 0; for (int i = 0; i < 8; i++) ts = ts << 8 | p[i]; long long d = msNow() - ts; pthread_mutex_lock(&MU); if (d >= 0 && d < 600000) c->rtt = (int)d; pthread_mutex_unlock(&MU); }
            free(p); continue;
        }
        int okg = grow(&acc, &an, &cap, p, (int)len); free(p); if (!okg) break;
        inMsg = !fin;
        if (fin) { wsPush(c, acc ? acc : calloc(1, 1), an); acc = NULL; an = 0; cap = 0; }
    }
    free(acc);
}
/* 받은 접속 스레드 수 (머리 · 본문을 받는 중 포함) · 받는 중 · 답을 기다리는 본문의 합 — MU */
static int ACTIVE; static long long REQMEM;
/* jdh_srv_limit 의 초당 횟수: 서버 · 보낸 곳 (IP) 마다 이번 초에 받은 접속 수 — MU · 칸이 모자라면 가장 오래된 것을 씀 */
typedef struct { int sid; unsigned ip; time_t sec; int n; } Rate;
static Rate RT[1024];
static int rateHit(int sid, unsigned ip, int lim) {   /* 1 = 넘음 */
    time_t now = time(NULL); unsigned h = (ip * 2654435761u) ^ (unsigned)sid; Rate *best = NULL;
    for (int i = 0; i < 8; i++) {
        Rate *r = &RT[(h + (unsigned)i) % 1024];
        if (r->sid == sid && r->ip == ip) { if (r->sec != now) { r->sec = now; r->n = 0; } return ++r->n > lim; }
        if (!best || r->sec < best->sec) best = r;
    }
    best->sid = sid; best->ip = ip; best->sec = now; best->n = 1; return 1 > lim;
}
static int srvLimBytes(int sid) { Conn *sv = slotOf(sid, K_SRV); return sv && sv->limBytes > 0 ? sv->limBytes : NET_CAP; }   /* MU */
static int srvLimRate(int sid) { Conn *sv = slotOf(sid, K_SRV); return sv ? sv->limRate : 0; }   /* MU */
/* 아직 요청을 다 보내지 않은 접속이 어디서 왔는지 — 한 주소가 말없는 접속으로 자리 (NET_PEND) 를 다 차지하지 못하게 (MU · 0 = 빈 칸) */
#define NET_PENDIP 64
static unsigned PENDIP[NET_PEND];
static int pendAdd(unsigned ip) {   /* 칸 번호 · -1 = 이 주소에서 너무 많음 */
    int n = 0, at = -1; if (!ip) ip = 1;
    for (int i = 0; i < NET_PEND; i++) if (PENDIP[i] == ip) n++; else if (!PENDIP[i]) at = i;
    if (n >= NET_PENDIP || at < 0) return -1;
    PENDIP[at] = ip; return at;
}
static void pendDone(int *at) { if (*at < 0) return; pthread_mutex_lock(&MU); PENDIP[*at] = 0; pthread_mutex_unlock(&MU); *at = -1; }
typedef struct { sk_t s; int sid; char addr[64]; TCred *cr; int pend; } Acc;
/* 남은 시간 (마감까지) 을 받기 시간 제한으로 — 0 이하면 마감 지남 */
static int dlLeft(sk_t s, time_t dl) { long left = (long)(dl - time(NULL)); if (left <= 0) return 0; skTimeout(s, (int)(left * 1000)); return 1; }
static int tokenCh(char ch) { return ch > 32 && ch < 127 && !strchr("()<>@,;:\\\"/[]?={}", ch); }
/* 요청 머리 검사 (보안 점검 6): 줄마다 "이름: 값" · 이름은 토큰 (빈칸 없음) · 값에 제어 문자 없음 · 이어 쓰기 (obs-fold) 없음 */
static int hdrValid(const char *hd) {
    for (const char *p = hd; *p; ) {
        const char *e = strchr(p, '\n'); size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln) {
            const char *co = memchr(p, ':', ln); if (!co || co == p) return 0;
            for (const char *q = p; q < co; q++) if (!tokenCh(*q)) return 0;
            for (const char *q = co + 1; q < p + ln; q++) { unsigned char ch = (unsigned char)*q; if ((ch < 32 && ch != '\t') || ch == 127) return 0; }
        }
        p = e ? e + 1 : p + ln;
    }
    return 1;
}
/* Content-Length: 숫자만 · 여러 번이면 모두 같아야 · -1 = 없음 · -2 = 틀림 */
static long long hdrLength(const char *hd) {
    long long v = -1;
    for (const char *p = hd; *p; ) {
        const char *e = strchr(p, '\n'); size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln > 15 && lowEq(p, "content-length:", 15)) {
            const char *q = p + 15, *z = p + ln; while (q < z && (*q == ' ' || *q == '\t')) q++; while (z > q && (z[-1] == ' ' || z[-1] == '\t')) z--;
            if (q == z || z - q > 10) return -2;
            long long x = 0; for (const char *r = q; r < z; r++) { if (*r < '0' || *r > '9') return -2; x = x * 10 + (*r - '0'); }
            if (v >= 0 && v != x) return -2;
            v = x;
        }
        p = e ? e + 1 : p + ln;
    }
    return v;
}
/* 속인 머리 막기: 한 번만 와야 하는 머리가 두 번 · Host 가 없거나 주소 모양이 아님 · 길이를 두 가지로 말함 → 거절 (앞의 프록시와 이 서버가 서로 다르게 읽는 틈을 없앰) */
static int hdrCount(const char *hd, const char *name) {
    size_t L = strlen(name); int n = 0;
    for (const char *p = hd; *p; ) { const char *e = strchr(p, '\n'); size_t ln = e ? (size_t)(e - p) : strlen(p); if (ln > L && p[L] == ':' && lowEq(p, name, L)) n++; p = e ? e + 1 : p + ln; }
    return n;
}
static int hdrLies(const char *hd, int v11) {   /* 1 = 거절 */
    static const char *ONE[] = {"host", "transfer-encoding", "origin", "upgrade", "sec-websocket-key", "sec-websocket-version", "authorization", "content-type", "content-encoding", "if-none-match", "range", "user-agent", "referer", NULL};
    for (int i = 0; ONE[i]; i++) if (hdrCount(hd, ONE[i]) > 1) return 1;
    char h[300] = ""; int has = hdrGet(hd, "host", h, sizeof h);
    if (!has && v11) return 1;
    if (has) {
        size_t L = strlen(h); if (L > 262) return 1;   /* 이름 255 + :포트 */
        const char *co = h[0] == '[' ? strchr(h, ']') : strchr(h, ':');
        if (h[0] == '[') { if (!co) return 1; for (const char *q = h + 1; q < co; q++) if (!strchr("0123456789abcdefABCDEF:.", *q)) return 1; co++; if (!*co) co = NULL; else if (*co != ':') return 1; }
        for (const char *q = h[0] == '[' ? "" : h; *q && q != co; q++) if (!((unsigned char)*q >= 128 || (*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || *q == '.' || *q == '-' || *q == '_')) return 1;
        if (co) { int pt = 0; for (const char *q = co + 1; *q; q++) { if (*q < '0' || *q > '9' || (pt = pt * 10 + *q - '0') > 65535) return 1; } }
    }
    long long len = hdrLength(hd); if (len == -2) return 1;
    return len >= 0 && hdrCount(hd, "transfer-encoding");
}
/* 「나는 이 주소에서 왔다」 고 말하는 머리 (X-Forwarded-For 등) 는 누구나 지어낼 수 있음 → 이 컴퓨터 · 같은 네트워크의 프록시가 붙인 것만 남기고, 인터넷에서 바로 온 접속의 것은 코드에 넘기기 전에 뺌 */
static int addrInside(const char *a) {
    unsigned b[4]; if (sscanf(a, "%u.%u.%u.%u", b, b + 1, b + 2, b + 3) != 4) return 0;
    return b[0] == 127 || b[0] == 10 || (b[0] == 172 && b[1] >= 16 && b[1] <= 31) || (b[0] == 192 && b[1] == 168) || (b[0] == 169 && b[1] == 254) || (b[0] == 100 && b[1] >= 64 && b[1] <= 127);
}
static void hdrForged(char *hd) {
    static const char *F[] = {"forwarded:", "x-forwarded", "x-real-ip:", "x-client-ip:", "client-ip:", "x-cluster-client-ip:", "true-client-ip:", "cf-connecting-ip", "fastly-client-ip:", "x-original-url:", "x-rewrite-url:", "x-original-host:", "x-host:", NULL};
    char *w = hd;
    for (const char *p = hd; *p; ) {
        const char *e = strchr(p, '\n'); size_t ln = e ? (size_t)(e - p) + 1 : strlen(p); int cut = 0;
        for (int i = 0; F[i] && !cut; i++) { size_t L = strlen(F[i]); cut = ln >= L && lowEq(p, F[i], L); }
        if (!cut) { memmove(w, p, ln); w += ln; }
        p += ln;
    }
    *w = 0;
}
/* ================= 정적 파일 · CORS (zer.serve · zer.cors) =================
 *   정적 파일: GET · HEAD 이고 zer.serve 의 경로 아래에 그 파일이 있으면 접속 스레드가 바로 보냄 (JB 코드의 차례를 기다리지 않음 · 밴 · 라우트와 상관없음)
 *     없으면 지금처럼 JB 코드로 (zer.route · receive) · 폴더면 끝에 / 를 붙여 301 · 폴더/ = 폴더/index.html
 *     디스크 (프로젝트 폴더로 실행: 고치면 바로 반영) 또는 메모리 (EXE 에 든 파일 · 등록할 때 넘겨받은 주소를 끝까지 씀)
 *     막는 것: .. · 점으로 시작하는 이름 (.env · .git) · \ : * ? " < > | · Windows 예약 이름 (CON · NUL …) · 끝이 점 · 빈칸 · 폴더 밖을 가리키는 링크 (리눅스)
 *     ETag (크기 + 수정 시각 / 내용 해시) · If-None-Match → 304 · Cache-Control: no-cache (늘 다시 물음) · nosniff
 *   CORS: 엔진이 모든 답에 붙임 (정적 · JB 코드 · 오류) · OPTIONS (미리 묻기) 는 엔진이 바로 204
 *     기본 = "*" (예전과 같음 · HTML · APK 게임이 다른 주소에서 접속) · zer.cors("srv", "https://a.com https://b.com") = 그 주소만 (쿠키 허용) · "" = 끔 (같은 주소만)
 *   등록한 마운트는 지우지 않음 (접속 스레드가 잠금 없이 읽음 · 바꾸는 일은 드묾) */
typedef struct { char *rel; const unsigned char *b; size_t n; unsigned long long h; } SvF;
typedef struct SvMount { char *pre, *disk; SvF *f; int nf; struct SvMount *next; } SvMount;
static int originIn(const char *list, const char *o) {   /* 빈칸 · 쉼표로 나눈 목록에 정확히 있는지 */
    size_t L = strlen(o); if (!L) return 0;
    for (const char *p = list; *p; ) {
        while (*p == ' ' || *p == ',' || *p == '\t') p++;
        const char *e = p; while (*e && *e != ' ' && *e != ',' && *e != '\t') e++;
        if ((size_t)(e - p) == L && !strncmp(p, o, L)) return 1;
        p = e;
    }
    return 0;
}
static void corsHdr(const Conn *sv, const char *hd, int pre, char *o, size_t n) {   /* MU 를 잡은 채로 · pre = 미리 묻기 (OPTIONS) */
    o[0] = 0; if (!sv) return;
    const char *pol = sv->corsSet ? (sv->cors ? sv->cors : "") : "*";
    if (!*pol) return;
    int any = !strcmp(pol, "*"); char org[300] = ""; hdrGet(hd, "origin", org, sizeof org);
    size_t w = 0;
    if (any) w += (size_t)snprintf(o, n, "Access-Control-Allow-Origin: *\n");
    else {
        if (!originIn(pol, org)) { snprintf(o, n, "Vary: Origin\n"); return; }   /* 목록에 없는 주소: 허용 머리 없음 → 브라우저가 막음 */
        w += (size_t)snprintf(o, n, "Access-Control-Allow-Origin: %s\nAccess-Control-Allow-Credentials: true\nVary: Origin\n", org);
    }
    if (pre && w < n) {
        char rh[300] = ""; hdrGet(hd, "access-control-request-headers", rh, sizeof rh);
        for (char *q = rh; *q; q++) if (!(tokenCh(*q) || *q == ',' || *q == ' ')) { rh[0] = 0; break; }
        snprintf(o + w, n - w, "Access-Control-Allow-Methods: GET, POST, PUT, PATCH, DELETE, OPTIONS\nAccess-Control-Allow-Headers: %s\nAccess-Control-Max-Age: 600\n", *rh ? rh : any ? "*" : "Content-Type, Authorization");
    }
}
/* WebSocket 은 CORS 를 거치지 않으므로 zer.cors 로 주소를 정했으면 여기서 봄 (다른 웹 페이지가 방문자의 쿠키로 접속하지 못하게) · Origin 이 없는 것 (EXE · 서버) 과 같은 주소는 됨 */
static int wsOriginOk(const Conn *sv, const char *hd) {
    if (!sv->corsSet || (sv->cors && !strcmp(sv->cors, "*"))) return 1;
    char org[300] = "", host[300] = ""; hdrGet(hd, "origin", org, sizeof org); if (!*org) return 1;
    hdrGet(hd, "host", host, sizeof host); const char *h = strstr(org, "://");
    return (h && *host && !strcmp(h + 3, host)) || originIn(sv->cors ? sv->cors : "", org);
}
static const char *mimeOf(const char *p) {
    static const char *M[][2] = {
        {"html", "text/html; charset=utf-8"}, {"htm", "text/html; charset=utf-8"}, {"css", "text/css; charset=utf-8"}, {"js", "text/javascript; charset=utf-8"}, {"mjs", "text/javascript; charset=utf-8"},
        {"json", "application/json; charset=utf-8"}, {"map", "application/json; charset=utf-8"}, {"txt", "text/plain; charset=utf-8"}, {"md", "text/markdown; charset=utf-8"}, {"xml", "application/xml; charset=utf-8"},
        {"svg", "image/svg+xml"}, {"png", "image/png"}, {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"gif", "image/gif"}, {"webp", "image/webp"}, {"avif", "image/avif"}, {"ico", "image/x-icon"}, {"bmp", "image/bmp"},
        {"wasm", "application/wasm"}, {"pdf", "application/pdf"}, {"zip", "application/zip"},
        {"mp3", "audio/mpeg"}, {"ogg", "audio/ogg"}, {"wav", "audio/wav"}, {"m4a", "audio/mp4"}, {"mp4", "video/mp4"}, {"webm", "video/webm"},
        {"woff", "font/woff"}, {"woff2", "font/woff2"}, {"ttf", "font/ttf"}, {"otf", "font/otf"}, {NULL, NULL}};
    const char *d = strrchr(p, '.'), *sl = strrchr(p, '/'); if (!d || (sl && d < sl)) return "application/octet-stream";
    for (int i = 0; M[i][0]; i++) { size_t L = strlen(M[i][0]); if (strlen(d + 1) == L && lowEq(d + 1, M[i][0], L)) return M[i][1]; }
    return "application/octet-stream";
}
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static int pctDecode(const char *in, size_t n, char *out, size_t on) {   /* %xx → 바이트 · %00 · 잘못된 꼴 · 너무 긺 = 0 */
    size_t w = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '%') { if (i + 2 >= n) return 0; int a = hexv(in[i + 1]), b = hexv(in[i + 2]); if (a < 0 || b < 0 || (!a && !b)) return 0; c = (unsigned char)(a * 16 + b); i += 2; }
        if (w + 1 >= on) return 0;
        out[w++] = (char)c;
    }
    out[w] = 0; return 1;
}
static int relOk(const char *rel) {   /* 폴더 안의 상대 경로로 안전한지 (이름마다) */
    static const char *RES[] = {"con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9", NULL};
    for (const char *p = rel; ; ) {
        const char *e = strchr(p, '/'); size_t L = e ? (size_t)(e - p) : strlen(p);
        if (!L) { if (!e) return 1; return 0; }   /* 끝의 / 는 됨 · // 는 안 됨 */
        if (p[0] == '.' || p[L - 1] == '.' || p[L - 1] == ' ') return 0;
        for (size_t i = 0; i < L; i++) { unsigned char c = (unsigned char)p[i]; if (c < 32 || c == 127 || strchr("\\:*?\"<>|", c)) return 0; }
        size_t bl = 0; while (bl < L && p[bl] != '.') bl++;
        for (int k = 0; RES[k]; k++) if (strlen(RES[k]) == bl && lowEq(p, RES[k], bl)) return 0;
        if (!e) return 1;
        p = e + 1;
    }
}
static SvF *svMem(SvMount *m, const char *rel) {   /* 이름 차례로 정렬해 둠 */
    int lo = 0, hi = m->nf - 1;
    while (lo <= hi) { int mid = (lo + hi) / 2, c = strcmp(m->f[mid].rel, rel); if (!c) return &m->f[mid]; if (c < 0) lo = mid + 1; else hi = mid - 1; }
    return NULL;
}
#ifdef _WIN32
typedef struct _stat64 SvStat;
#define svStat(p, s) _stat64(p, s)
/* 링크 (심볼릭 · 정션 · 마운트) 를 모두 따라간 진짜 자리 — 못 알아내면 NULL */
static wchar_t *svReal(const char *p) {
    int k = MultiByteToWideChar(CP_ACP, 0, p, -1, NULL, 0); if (k <= 0) return NULL;
    wchar_t *w = malloc(sizeof(wchar_t) * (size_t)k), *o = NULL; if (!w) return NULL;
    MultiByteToWideChar(CP_ACP, 0, p, -1, w, k);
    HANDLE h = CreateFileW(w, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL); free(w);   /* BACKUP_SEMANTICS = 폴더도 열림 */
    if (h == INVALID_HANDLE_VALUE) return NULL;
    DWORD n = GetFinalPathNameByHandleW(h, NULL, 0, 0);
    if (n && (o = malloc(sizeof(wchar_t) * ((size_t)n + 1)))) { DWORD g = GetFinalPathNameByHandleW(h, o, n + 1, 0); if (!g || g > n) { free(o); o = NULL; } }
    CloseHandle(h); return o;
}
static int svInside(const char *dir, const char *file) {
    wchar_t *d = svReal(dir), *f = svReal(file); int ok = 0;
    if (d && f) { size_t L = wcslen(d); while (L && d[L - 1] == L'\\') L--; ok = !wcsncmp(d, f, L) && f[L] == L'\\'; }
    free(d); free(f); return ok;
}
#else
typedef struct stat SvStat;
#define svStat(p, s) stat(p, s)
#endif
/* 1 = 답함 (파일 · 304 · 301) · 0 = 이 경로의 파일이 없음 → JB 코드로 */
static int svTry(Io *io, SvMount *ms, const char *method, const char *target, const char *hd, const char *cx) {
    int head = !strcmp(method, "HEAD"); if (!head && strcmp(method, "GET")) return 0;
    size_t tl = strcspn(target, "?#"); char path[4096]; if (!pctDecode(target, tl, path, sizeof path)) return 0;
    SvMount *m = NULL; size_t ml = 0;
    for (SvMount *k = ms; k; k = k->next) {
        size_t L = strlen(k->pre); int hit = L == 1 || (!strncmp(path, k->pre, L) && (path[L] == '/' || !path[L]));
        if (hit && (!m || L > ml)) { m = k; ml = L; }
    }
    if (!m) return 0;
    const char *r0 = path + ml; while (*r0 == '/') r0++;
    char rel[4200]; snprintf(rel, sizeof rel, "%s", r0);
    if (*rel && !relOk(rel)) return 0;
    size_t rl = strlen(rel); int dirReq = !rl ? path[strlen(path) - 1] == '/' : rel[rl - 1] == '/';   /* 끝이 / = 폴더를 물음 → index.html */
    if (dirReq) snprintf(rel + rl, sizeof rel - rl, "index.html");
    const unsigned char *mb = NULL; unsigned long long n = 0; FILE *f = NULL; char etag[64] = ""; int isDir = 0;
    if (m->disk) {
        char full[4600]; snprintf(full, sizeof full, "%s/%s", m->disk, rel);
        SvStat st; if (svStat(full, &st)) return 0;
        if (S_ISDIR(st.st_mode)) isDir = 1;
        else {
            if (!S_ISREG(st.st_mode)) return 0;
#ifdef _WIN32
            if (!svInside(m->disk, full)) return 0;   /* 폴더 밖을 가리키는 링크 · 정션 */
#else
            { char rp[4096], rd[4096]; size_t dl; if (!realpath(full, rp) || !realpath(m->disk, rd) || strncmp(rp, rd, dl = strlen(rd)) || rp[dl] != '/') return 0; }   /* 폴더 밖을 가리키는 링크 */
#endif
            n = (unsigned long long)st.st_size; snprintf(etag, sizeof etag, "\"%llx-%llx\"", n, (unsigned long long)st.st_mtime);
            if (!(f = fopen(full, "rb"))) return 0;
            { extern char *jb_head_lie(const char *, const unsigned char *, size_t, size_t); unsigned char h[4096]; size_t k = fread(h, 1, sizeof h, f); char *lie = jb_head_lie(rel, h, k, (size_t)n); rewind(f);   /* 받은 파일을 이름만 그림으로 해 둔 실행 파일 · 웹페이지는 보내지 않음 */
              if (lie) { static volatile int told; if (told < 20) { told++; fprintf(stderr, "⚠ 보내지 않음: %s\n", lie); fflush(stderr); } free(lie); fclose(f); return 0; } }
        }
    } else {
        SvF *x = *rel ? svMem(m, rel) : NULL;
        if (x) { mb = x->b; n = x->n; snprintf(etag, sizeof etag, "\"%llx-%llx\"", n, x->h); }
        else { char ix[4300]; snprintf(ix, sizeof ix, "%s%sindex.html", rel, *rel ? "/" : ""); if (!dirReq && svMem(m, ix)) isDir = 1; else return 0; }
    }
    if (isDir) {   /* 폴더: 끝에 / 를 붙여 다시 (상대 경로의 그림 · 스크립트가 맞게) */
        if (dirReq) return 0;
        while (tl > 1 && target[0] == '/' && (target[1] == '/' || target[1] == '\\')) { target++; tl--; }   /* //다른주소 로 보내지 않게 */
        char loc[4400]; snprintf(loc, sizeof loc, "Location: %.*s/%s", (int)tl, target, target + tl);
        srvReply(io, 301, loc, cx, (const unsigned char *)"moved", 5); return 1;
    }
    char inm[160] = ""; hdrGet(hd, "if-none-match", inm, sizeof inm);
    char hh[400]; snprintf(hh, sizeof hh, "Content-Type: %s\nETag: %s\nCache-Control: no-cache\nX-Content-Type-Options: nosniff", mimeOf(rel), etag);
    if (*inm && (strstr(inm, etag) || !strcmp(inm, "*"))) { if (f) fclose(f); srvHead(io, 304, hh, cx, (long long)n); return 1; }
    if (srvHead(io, 200, hh, cx, (long long)n) && !head) {
        if (mb) ioSend(io, mb, (size_t)n);
        else { char *b = malloc(65536); size_t k; while (b && (k = fread(b, 1, 65536, f)) > 0) if (!ioSend(io, b, k)) break; free(b); }
    }
    if (f) fclose(f);
    return 1;
}
static void *connBody(Acc *xp) {
    Acc x = *xp;
    sk_t s = x.s; Io io0 = {s, NULL, NULL, 0}, *io = &io0;
    time_t dl = time(NULL) + SRV_DEADLINE;   /* 머리 + 본문을 받는 마감 (느리게 보내기 막음) */
    skTimeout(s, SRV_DEADLINE * 1000); skSndTimeout(s, SRV_SNDTIMEO);
    if (x.cr) { io->t = tlsAccept(s, x.cr); if (!io->t) { pthread_mutex_lock(&MU); credDrop(x.cr); pthread_mutex_unlock(&MU); shutdown(s, 2); skClose(s); return NULL; } }
    /* 머리 (64KB 까지 · NUL 은 받지 않음) */
    int cap = 65536 + 1, n = 0, scan = 0, bad = 0; char *buf = malloc((size_t)cap), *end = NULL;
    while (!end && n < cap - 1) {
        if (!dlLeft(s, dl)) { bad = 408; break; }
        int k = ioRecv(io, buf + n, cap - 1 - n); if (k <= 0) { if (k < 0 && skTimedOut()) bad = 408; break; }
        if (memchr(buf + n, 0, (size_t)k)) { bad = 400; break; }
        n += k; buf[n] = 0;
        end = strstr(buf + scan, "\r\n\r\n"); scan = n > 3 ? n - 3 : 0;   /* 새로 받은 곳만 다시 찾음 */
    }
    if (!end) {
        if (bad == 400) srvBye(io, 400, "bad request");
        else if (bad == 408) srvBye(io, 408, "request timeout");
        else if (n >= cap - 1) srvBye(io, 431, "request header too large");
        else ioClose(io);
        free(buf); return NULL;
    }
    *end = 0; char *bodyAt = end + 4; int have = n - (int)(bodyAt - buf);
    char *nl = strstr(buf, "\r\n"); if (nl) *nl = 0;
    /* 요청 줄: "방법 경로 HTTP/1.x" — 방법은 대문자 16자까지 · 경로는 / 로 시작 · 4096자까지 */
    char method[17], target[4096]; int ml = 0;
    const char *q = buf; while (*q >= 'A' && *q <= 'Z' && ml < 16) method[ml++] = *q++; method[ml] = 0;
    if (!ml || *q != ' ') { srvBye(io, ml >= 16 ? 501 : 400, "bad request"); free(buf); return NULL; }
    q++; const char *sp = strchr(q, ' ');
    if (!sp || *q != '/') { srvBye(io, 400, "bad request"); free(buf); return NULL; }
    if ((size_t)(sp - q) >= sizeof target) { srvBye(io, 414, "URI too long"); free(buf); return NULL; }
    memcpy(target, q, (size_t)(sp - q)); target[sp - q] = 0;
    for (const char *t = target; *t; t++) if ((unsigned char)*t <= 32 || *t == 127) { srvBye(io, 400, "bad request"); free(buf); return NULL; }
    if (strncmp(sp + 1, "HTTP/1.", 7) || !sp[8] || sp[9]) { srvBye(io, 400, "bad request"); free(buf); return NULL; }
    /* 머리 → "이름: 값\n…" */
    char *hd = malloc(strlen(nl ? nl + 2 : "") + 2), *hw = hd;
    for (const char *p = nl ? nl + 2 : ""; *p; p++) {   /* 줄 끝은 CRLF 만 (CR 하나 · LF 하나는 400 — 앞의 프록시와 해석이 어긋나지 않게) */
        if (*p == '\r') { if (p[1] != '\n') { free(hd); srvBye(io, 400, "bad request"); free(buf); return NULL; } continue; }
        if (*p == '\n' && (p == (nl ? nl + 2 : "") || p[-1] != '\r')) { free(hd); srvBye(io, 400, "bad request"); free(buf); return NULL; }
        *hw++ = *p;
    }
    *hw = 0;
    if (!hdrValid(hd) || hdrLies(hd, sp[8] != '0')) { free(hd); srvBye(io, 400, "bad request"); free(buf); return NULL; }
    if (!addrInside(x.addr)) hdrForged(hd);
    char up[32] = "", key[128] = "", te[64] = "", ver[16] = "";
    hdrGet(hd, "upgrade", up, sizeof up); hdrGet(hd, "sec-websocket-key", key, sizeof key); hdrGet(hd, "transfer-encoding", te, sizeof te); hdrGet(hd, "sec-websocket-version", ver, sizeof ver);
    if (*up && lowEq(up, "websocket", 10) && *key) {   /* 10 = 끝의 0 까지 */
        /* ---- WebSocket ---- (GET · 판 13 · 키는 base64 24자) */
        pendDone(&xp->pend);
        if (strcmp(method, "GET") || strcmp(ver, "13") || strlen(key) != 24 || *te || hdrLength(hd) > 0) { free(hd); free(buf); srvBye(io, 400, "bad websocket request"); return NULL; }
        pthread_mutex_lock(&MU);
        { Conn *s0 = slotOf(x.sid, K_SRV); int ok = !s0 || wsOriginOk(s0, hd);
          if (!ok) { pthread_mutex_unlock(&MU); free(hd); free(buf); srvBye(io, 403, "origin not allowed"); return NULL; } }
        int nws = 0; for (int i = 0; i < NET_MAX; i++) if (CN[i].kind == K_WS && CN[i].srv) nws++;
        Conn *sv = slotOf(x.sid, K_SRV); Conn *c = sv && slotCount(1) < NET_ACC && nws < NET_WSMAX ? slotNew(K_WS) : NULL;   /* WebSocket 은 HTTP 자리를 남김 */
        if (c) { c->srv = x.sid; c->sk = (long long)s; c->tls = io->t; c->running = 1; c->method = sdup("GET"); c->url = sdup(target); c->headers = hd; hd = NULL; snprintf(c->addr, sizeof c->addr, "%s", x.addr); c->seq = ++SEQ; }
        pthread_mutex_unlock(&MU);
        if (!c) { free(hd); free(buf); srvBye(io, 503, "server busy"); return NULL; }
        char cat[200], acc[64]; unsigned char dg[20];
        snprintf(cat, sizeof cat, "%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", key); sha1((const unsigned char *)cat, strlen(cat), dg); b64(dg, 20, acc);
        char resp[256]; int rl = snprintf(resp, sizeof resp, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n", acc);
        int ok = ioSend(io, resp, (size_t)rl);
        skTimeout(s, WS_IDLE);   /* 조용하면 ping (srvWsLoop) */
        io->pre = (const unsigned char *)bodyAt; io->pn = have;   /* 악수와 같이 온 첫 틀 */
        WArg wa = {c, io}; pthread_t wt; int wok = ok && pthread_create(&wt, NULL, wsWriter, &wa) == 0;
        pthread_mutex_lock(&MU); c->rtt = -1; c->wstate = wok ? 1 : 2; c->ready = 1; if (!wok) c->wdead = 1; pthread_mutex_unlock(&MU);
        if (wok) {
            pthread_mutex_lock(&MU); int lb = srvLimBytes(x.sid), lr = srvLimRate(x.sid); pthread_mutex_unlock(&MU);
            srvWsLoop(c, io, lb, lr);
            pthread_mutex_lock(&MU); c->wexit = 1; pthread_cond_broadcast(&WCV); pthread_mutex_unlock(&MU);
            pthread_join(wt, NULL);   /* 남은 것 (close 답 등) 을 보내고 끝남 · 막혀도 SO_SNDTIMEO 까지 */
        }
        free(buf);
        pthread_mutex_lock(&MU);
        c->sk = -1; c->tls = NULL; c->running = 0; if (c->wstate == 1) c->wstate = 2;
        if (c->released) slotFree(c);
        pthread_mutex_unlock(&MU);
        ioClose(io);
        return NULL;
    }
    if (hdrLength(hd) <= 0) pendDone(&xp->pend);   /* 본문이 없으면 다 받음 */
    /* ---- CORS · 정적 파일 ---- 본문을 받기 전 · JB 코드 (차례) 를 거치지 않고 이 스레드가 바로 답함 */
    char cx[1024]; SvMount *ms = NULL;
    pthread_mutex_lock(&MU); { Conn *sv0 = slotOf(x.sid, K_SRV); corsHdr(sv0, hd, !strcmp(method, "OPTIONS"), cx, sizeof cx); ms = sv0 ? sv0->mounts : NULL; } pthread_mutex_unlock(&MU);
    if (!strcmp(method, "OPTIONS")) { free(hd); free(buf); srvReply(io, 204, NULL, cx, NULL, 0); ioClose(io); return NULL; }   /* 브라우저의 미리 묻기 */
    if (ms && svTry(io, ms, method, target, hd, cx)) {
        pthread_mutex_lock(&MU); { Conn *sv0 = slotOf(x.sid, K_SRV); if (sv0) sv0->nstatic++; } pthread_mutex_unlock(&MU);
        free(hd); free(buf); ioClose(io); return NULL;
    }
    /* ---- HTTP ---- */
    if (*te) { free(hd); free(buf); srvBye(io, 411, "Content-Length required (chunked is not supported)"); return NULL; }
    long long want = hdrLength(hd);
    if (want == -2) { free(hd); free(buf); srvBye(io, 400, "bad Content-Length"); return NULL; }
    if (want < 0) want = 0;
    pthread_mutex_lock(&MU); int limB = srvLimBytes(x.sid); pthread_mutex_unlock(&MU);
    if (want > limB) { free(hd); free(buf); srvBye(io, 413, "body too large"); return NULL; }   /* jdh_srv_limit 의 최대 바이트 (없으면 16MB) */
    /* 본문을 받기 전에: 자리가 있는지 · 본문 메모리 예산 (REQ_BUDGET) 을 먼저 잡음 */
    pthread_mutex_lock(&MU);
    int room = slotOf(x.sid, K_SRV) && slotCount(1) < NET_ACC && REQMEM + want <= REQ_BUDGET;
    if (room) REQMEM += want;
    pthread_mutex_unlock(&MU);
    if (!room) { free(hd); free(buf); srvBye(io, 503, "server busy"); return NULL; }
    unsigned char *body = malloc((size_t)want + 1); int got = have < want ? have : (int)want;
    memcpy(body, bodyAt, (size_t)got);
    while (got < want) {   /* 마감 안에 */
        if (!dlLeft(s, dl)) break;
        int k = ioRecv(io, body + got, (int)(want - got > (1 << 30) ? (1 << 30) : want - got)); if (k <= 0) break;
        got += k;
    }
    if (got < want) { free(body); free(hd); free(buf); pthread_mutex_lock(&MU); REQMEM -= want; pthread_mutex_unlock(&MU); srvBye(io, 408, "request timeout"); return NULL; }
    body[want] = 0; free(buf); pendDone(&xp->pend);
    pthread_mutex_lock(&MU);
    Conn *sv = slotOf(x.sid, K_SRV); Conn *c = sv && slotCount(1) < NET_ACC ? slotNew(K_REQ) : NULL;
    if (c) {
        c->srv = x.sid; c->method = sdup(method); c->url = sdup(target); c->headers = hd; hd = NULL; c->req = body; body = NULL; c->reqn = (int)want;
        snprintf(c->addr, sizeof c->addr, "%s", x.addr); c->seq = ++SEQ; c->ready = 1; c->running = 1; c->tReady = msNow();
        struct timespec ts; ts.tv_sec = time(NULL) + 30; ts.tv_nsec = 0;
        while (!c->done && time(NULL) < ts.tv_sec) pthread_cond_timedwait(&CV, &MU, &ts);
    }
    int had = c != NULL, done = c && c->done, st = done ? c->rst : 503, rn = done ? c->rn : 0;
    char *rh = done ? c->rhead : NULL; unsigned char *rb = done ? c->rbody : NULL;
    if (c) { c->rhead = NULL; c->rbody = NULL; c->running = 0; slotFree(c); }
    REQMEM -= want;
    pthread_mutex_unlock(&MU);
    free(hd); free(body);
    if (done) srvReply(io, st, rh, cx, rb, rn);   /* 받지 않는 클라이언트면 SO_SNDTIMEO 에서 끝남 */
    else { const char *m = had ? "no response" : "server busy"; srvReply(io, 503, NULL, cx, (const unsigned char *)m, (int)strlen(m)); }
    free(rh); free(rb);
    ioClose(io);
    return NULL;
}
static void *connThread(void *a) {
    Acc x = *(Acc *)a; free(a);
    connBody(&x); pendDone(&x.pend);
    pthread_mutex_lock(&MU); ACTIVE--; pthread_mutex_unlock(&MU);
    return NULL;
}
static void tlsMaybeReload(Conn *sv);
static void *srvThread(void *a) {
    Conn *sv = a; sk_t L = (sk_t)sv->sk; int sid = sv->id;
    for (;;) {
        struct sockaddr_in ad; sklen_t al = sizeof ad;
        sk_t k = accept(L, (struct sockaddr *)&ad, &al);
        pthread_mutex_lock(&MU); int stop = sv->released; pthread_mutex_unlock(&MU);
        if (k == SK_BAD) { if (stop) break; skSleep(20); continue; }
        if (stop) { skClose(k); break; }
        unsigned ipv = ntohl(ad.sin_addr.s_addr);
        pthread_mutex_lock(&MU); int lr = sv->limRate, over = lr > 0 && rateHit(sid, ipv, lr), pat = over || ACTIVE >= NET_PEND ? -1 : pendAdd(ipv), full = pat < 0; if (!full) ACTIVE++; pthread_mutex_unlock(&MU);
        if (full) { shutdown(k, 2); skClose(k); continue; }   /* 접속이 너무 많음 (전체 · 또는 이 IP 의 초당 횟수) — 스레드 · 메모리를 쓰기 전에 닫음 */
        tlsMaybeReload(sv);
        Acc *x = malloc(sizeof *x); x->s = k; x->sid = sid; x->pend = pat;
        pthread_mutex_lock(&MU); x->cr = sv->cred; if (x->cr) x->cr->ref++; pthread_mutex_unlock(&MU);
        const unsigned char *ip = (const unsigned char *)&ad.sin_addr; snprintf(x->addr, sizeof x->addr, "%u.%u.%u.%u:%u", ip[0], ip[1], ip[2], ip[3], (unsigned)ntohs(ad.sin_port));
        pthread_t t; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&t, &at, connThread, x)) { pthread_mutex_lock(&MU); credDrop(x->cr); ACTIVE--; PENDIP[pat] = 0; pthread_mutex_unlock(&MU); free(x); skClose(k); }
        pthread_attr_destroy(&at);
    }
#ifndef _WIN32
    skClose(L);
#endif
    pthread_mutex_lock(&MU); sv->running = 0; credDrop(sv->cred); slotFree(sv); pthread_mutex_unlock(&MU);
    return NULL;
}
static int srvOpen(int port, int flags, TCred *cr) {   /* cr 은 넘겨받음 (실패하면 버림) */
    if (port < 0 || port > 65535 || !skInit()) { pthread_mutex_lock(&MU); credDrop(cr); pthread_mutex_unlock(&MU); return 0; }
    sk_t L = socket(AF_INET, SOCK_STREAM, 0); if (L == SK_BAD) { pthread_mutex_lock(&MU); credDrop(cr); pthread_mutex_unlock(&MU); return 0; }
#ifndef _WIN32
    { int one = 1; setsockopt(L, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); }   /* 닫은 접속 (TIME_WAIT) 이 남아도 다시 열 수 있게 · Windows 는 기본이 그럼 */
#endif
    struct sockaddr_in ad; memset(&ad, 0, sizeof ad); ad.sin_family = AF_INET; ad.sin_port = htons((unsigned short)port);
    ad.sin_addr.s_addr = htonl((flags & 1) ? INADDR_LOOPBACK : INADDR_ANY);
    if (bind(L, (struct sockaddr *)&ad, sizeof ad) || listen(L, 64)) { skClose(L); pthread_mutex_lock(&MU); credDrop(cr); pthread_mutex_unlock(&MU); return 0; }
    sklen_t al = sizeof ad; getsockname(L, (struct sockaddr *)&ad, &al);
    pthread_mutex_lock(&MU);
    Conn *c = slotCount(2) < NET_SRV ? slotNew(K_SRV) : NULL; int id = 0;
    if (c) { c->sk = (long long)L; c->port = ntohs(ad.sin_port); c->cred = cr; cr = NULL; id = c->id; if (!spawn(srvThread, c)) { cr = c->cred; c->cred = NULL; slotFree(c); id = 0; } }
    credDrop(cr);
    pthread_mutex_unlock(&MU);
    if (!id) skClose(L);
    return id;
}
int jdh_srv_listen(int port, int flags) { return srvOpen(port, flags, NULL); }
/* https · wss: .pfx (인증서 + 개인 키) — 프로젝트 파일 (EXE 에 들어 있는 것) → 디스크 (절대 경로 · 지금 폴더 · 실행 파일 폴더 기준) */
extern const unsigned char *proj_bytes(const char *path, size_t *len);
extern const char *JB_EXE_DIR;
static unsigned char *diskRead(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET);
    if (L <= 0 || L > (16 << 20)) { fclose(f); return NULL; }
    unsigned char *b = malloc((size_t)L); *n = fread(b, 1, (size_t)L, f); fclose(f); return b;
}
/* 인증서 파일 읽기 — 프로젝트 파일 (EXE 에 든 것 · *disk = NULL) → 디스크 (지금 폴더 · 절대 경로 → 실행 파일 폴더 · *disk = 읽은 경로) */
static unsigned char *credRead(const char *p, size_t *n, char **disk) {
    *disk = NULL; size_t pn = 0; const unsigned char *pb = proj_bytes(p, &pn);
    if (pb) { unsigned char *b = malloc(pn ? pn : 1); memcpy(b, pb, pn); *n = pn; return b; }
    unsigned char *b = diskRead(p, n); if (b) { *disk = sdup(p); return b; }
    int abs = p[0] == '/' || p[0] == '\\' || (p[0] && p[1] == ':');
    if (!abs && JB_EXE_DIR) { char full[4096]; snprintf(full, sizeof full, "%s/%s", JB_EXE_DIR, p); if ((b = diskRead(full, n))) { *disk = sdup(full); return b; } }
    return NULL;
}
static int isPem(const unsigned char *b, size_t n) {   /* 앞 4KB 안에 "-----BEGIN " 이 있으면 PEM */
    for (size_t i = 0; i + 11 <= n && i < 4096; i++) if (!memcmp(b + i, "-----BEGIN ", 11)) return 1;
    return 0;
}
static long long mtimeOf(const char *p) { struct stat st; return p && !stat(p, &st) ? (long long)st.st_mtime : -1; }
static void wipeFree(unsigned char *b, size_t n) { if (b) { memset(b, 0, n); free(b); } }
/* a = .pfx (b = 비밀번호) 또는 PEM 인증서 (b = PEM 개인 키 파일) — *pem = PEM 인지 · da · db = 디스크에서 읽은 경로 (다시 읽기 · 없으면 NULL) */
static TCred *credLoad(const char *a, const char *b, int *pem, char **da, char **db) {
    *pem = 0; *da = *db = NULL; TLS_WHY[0] = 0; size_t n = 0; unsigned char *x = credRead(a, &n, da);
    if (!x) { tlsWhy("인증서 파일이 없음", 0); return NULL; }
    TCred *cr = NULL;
    if (isPem(x, n)) {
        *pem = 1; size_t kn = 0; unsigned char *k = b && *b ? credRead(b, &kn, db) : NULL;
        if (k) { cr = credPem(x, n, k, kn); wipeFree(k, kn); } else tlsWhy("개인 키 파일이 없음", 0);
    } else if (!(cr = credNew(x, n, b)) && !TLS_WHY[0]) tlsWhy(".pfx 를 열지 못함 (비밀번호가 틀렸거나 .pfx 가 아님)", 0);
    wipeFree(x, n);
    return cr;
}
static int tlsRecheck(void) { const char *e = getenv("JB_TLS_RECHECK"); int v = e ? atoi(e) : 0; return v > 0 ? v : 3600; }   /* 인증서 파일을 다시 볼 간격 (초 · 시험용으로 바꿀 수 있음) */
/* 접속을 받을 때 · tlsRecheck 초마다 디스크의 인증서 파일이 바뀌었는지 보고 바뀌었으면 새 접속부터 새 인증서 (Let's Encrypt 는 90일마다 바뀜 · 서버를 다시 켜지 않음)
 *   새 것을 못 읽으면 (쓰는 도중 · 짝이 안 맞음) 옛 것을 계속 쓰고 다음에 다시 봄 · 이미 열린 연결은 옛 인증서로 끝까지 */
static void tlsMaybeReload(Conn *sv) {
    long long now = (long long)time(NULL);
    pthread_mutex_lock(&MU);
    if (!sv->tlsA || now - sv->tlsChk < tlsRecheck()) { pthread_mutex_unlock(&MU); return; }
    sv->tlsChk = now; char *a = sdup(sv->tlsA), *b = sv->tlsB ? sdup(sv->tlsB) : NULL; int pem = sv->tlsPem; long long ma = sv->tlsMa, mb = sv->tlsMb;
    pthread_mutex_unlock(&MU);
    long long na = mtimeOf(a), nb = pem ? mtimeOf(b) : -1;
    if (na >= 0 && (na != ma || nb != mb)) {
        int p2; char *da, *db; TCred *cr = credLoad(a, b, &p2, &da, &db);
        pthread_mutex_lock(&MU);
        if (cr) { TCred *old = sv->cred; sv->cred = cr; credDrop(old); sv->tlsMa = na; sv->tlsMb = nb; sv->tlsReloads++; }
        pthread_mutex_unlock(&MU);
        free(da); free(db);
    }
    free(a); if (b) { memset(b, 0, strlen(b)); free(b); }
}
/* a = 인증서 (.pfx 또는 PEM 인증서 · fullchain.pem) · b = .pfx 의 비밀번호 또는 PEM 개인 키 파일 (privkey.pem) — 내용으로 구분 */
int jdh_srv_listen_tls(int port, int flags, const char *a, const char *b) {
    if (!a || !*a) return 0;
    int pem; char *da, *db; TCred *cr = credLoad(a, b, &pem, &da, &db);
    if (!cr) { free(da); free(db); return 0; }
    int id = srvOpen(port, flags, cr);
    pthread_mutex_lock(&MU); Conn *c = id ? slotOf(id, K_SRV) : NULL;
    if (c && da && (!pem || db)) {   /* 디스크에서 읽은 것만 다시 읽음 (EXE 에 든 것은 바뀌지 않음) */
        c->tlsA = da; da = NULL; c->tlsPem = pem; c->tlsB = pem ? db : (b ? sdup(b) : NULL); if (pem) db = NULL;
        c->tlsMa = mtimeOf(c->tlsA); c->tlsMb = pem ? mtimeOf(c->tlsB) : -1; c->tlsChk = (long long)time(NULL);
    }
    pthread_mutex_unlock(&MU);
    free(da); free(db);
    return id;
}
int jdh_srv_tls_reloads(int sid) { pthread_mutex_lock(&MU); Conn *c = slotOf(sid, K_SRV); int n = c ? c->tlsReloads : 0; pthread_mutex_unlock(&MU); return n; }
/* 디도스 막기 (라이브러리 코드에서 설정): max_bytes = HTTP 본문 · WebSocket 메시지 최대 바이트 (0 = 기본 16MB · 1 ~ 16MB)
 *   per_sec = 보낸 곳 (IP) 마다 초당 새 접속 수 · WebSocket 연결마다 초당 틀 수 (0 = 제한 없음) — 넘으면 접속은 바로 끊고 WebSocket 은 1008 로 닫음 */
int jdh_srv_limit(int sid, int max_bytes, int per_sec) {
    if (max_bytes < 0 || max_bytes > NET_CAP || per_sec < 0) return 0;
    pthread_mutex_lock(&MU); Conn *c = slotOf(sid, K_SRV); if (c) { c->limBytes = max_bytes; c->limRate = per_sec; } pthread_mutex_unlock(&MU);
    return c != NULL;
}
/* zer.cors: origins NULL = 기본 ("*") · "" = 끔 · "https://a.com https://b.com" = 그 주소만 */
int jdh_srv_cors(int sid, const char *origins) {
    pthread_mutex_lock(&MU); Conn *c = slotOf(sid, K_SRV);
    if (c) { free(c->cors); c->cors = origins ? sdup(origins) : NULL; c->corsSet = origins != NULL; }
    pthread_mutex_unlock(&MU); return c != NULL;
}
/* zer.serve: pre = "/" · "/static" (끝에 / 없음) · disk = 절대 경로 (디스크) 또는 NULL (메모리: rels · bufs · lens 를 nf 개 — bufs 는 끝까지 살아 있어야 함)
 *   같은 pre 를 다시 부르면 바꿈 (옛 것은 목록에서만 뺌) */
static int svCmp(const void *a, const void *b) { return strcmp(((const SvF *)a)->rel, ((const SvF *)b)->rel); }
int jdh_srv_serve(int sid, const char *pre, const char *disk, int nf, const char *const *rels, const unsigned char *const *bufs, const size_t *lens) {
    if (!pre || pre[0] != '/' || nf < 0) return 0;
    SvMount *m = calloc(1, sizeof *m); m->pre = sdup(pre); m->disk = disk ? sdup(disk) : NULL;
    if (nf) m->f = calloc((size_t)nf, sizeof(SvF));
    for (int i = 0; i < nf; i++) {
        unsigned long long h = 1469598103934665603ULL; for (size_t k = 0; k < lens[i]; k++) { h ^= bufs[i][k]; h *= 1099511628211ULL; }   /* FNV-1a (ETag) */
        m->f[i].rel = sdup(rels[i]); m->f[i].b = bufs[i]; m->f[i].n = lens[i]; m->f[i].h = h;
    }
    m->nf = nf; if (nf > 1) qsort(m->f, (size_t)nf, sizeof(SvF), svCmp);
    pthread_mutex_lock(&MU); Conn *c = slotOf(sid, K_SRV);
    if (c) { for (SvMount **pp = &c->mounts; *pp; pp = &(*pp)->next) if (!strcmp((*pp)->pre, pre)) { *pp = (*pp)->next; break; } m->next = c->mounts; c->mounts = m; }
    pthread_mutex_unlock(&MU); return c != NULL;
}
long long jdh_srv_static_count(int sid) { pthread_mutex_lock(&MU); Conn *c = slotOf(sid, K_SRV); long long r = c ? c->nstatic : 0; pthread_mutex_unlock(&MU); return r; }
int jdh_srv_port(int sid) { pthread_mutex_lock(&MU); Conn *c = slotOf(sid, K_SRV); int r = c ? c->port : 0; pthread_mutex_unlock(&MU); return r; }
void jdh_srv_close(int sid) {
    pthread_mutex_lock(&MU); Conn *c = slotOf(sid, K_SRV);
    if (c) {
        c->released = 1;
#ifdef _WIN32
        closesocket((sk_t)c->sk);   /* accept 가 깨어남 */
#else
        shutdown((sk_t)c->sk, SHUT_RDWR);
#endif
    }
    pthread_mutex_unlock(&MU);
}
static int srvTake(int sid, int kind) {
    pthread_mutex_lock(&MU); Conn *best = NULL;
    if (slotOf(sid, K_SRV)) for (int i = 0; i < NET_MAX; i++) { Conn *c = &CN[i]; if (c->kind == kind && c->srv == sid && c->ready && !c->taken && !c->released && (!best || c->seq < best->seq)) best = c; }
    int r = 0; if (best) { best->taken = 1; r = best->id; }
    pthread_mutex_unlock(&MU); return r;
}
int jdh_srv_next(int sid) { return srvTake(sid, K_REQ); }
int jdh_srv_ws(int sid) { return srvTake(sid, K_WS); }
static Conn *accOf(int id) {   /* MU 를 잡은 채로 — 꺼낸 요청 · 서버가 받은 WebSocket */
    Conn *c = slotOf(id, K_REQ); if (c && c->taken && !c->done) return c;
    c = slotOf(id, K_WS); return c && c->srv && c->taken ? c : NULL;
}
int jdh_req_info(int id, int what, char *out, int n) {
    pthread_mutex_lock(&MU); Conn *c = accOf(id); int r = -1;
    if (c) {
        const char *v = what == 0 ? c->method : what == 1 ? c->url : what == 2 ? c->headers : what == 3 ? c->addr : NULL;
        if (v) { r = (int)strlen(v); if (out && n > 0) snprintf(out, (size_t)n, "%s", v); }
    }
    pthread_mutex_unlock(&MU); return r;
}
int jdh_req_size(int rid) { pthread_mutex_lock(&MU); Conn *c = accOf(rid); int r = c && c->kind == K_REQ ? c->reqn : 0; pthread_mutex_unlock(&MU); return r; }
int jdh_req_read(int rid, int offset, void *buf, int n) {
    pthread_mutex_lock(&MU); Conn *c = accOf(rid); int k = 0;
    if (c && c->kind == K_REQ && offset >= 0 && offset < c->reqn && n > 0 && buf) { k = c->reqn - offset < n ? c->reqn - offset : n; memcpy(buf, c->req + offset, (size_t)k); }
    pthread_mutex_unlock(&MU); return k;
}
#define LAT_N 1024
#define SLOW_WARN_MS 200
int jdh_req_respond(int rid, int status, const char *headers, const void *body, int n) {
    if (status < 100 || status > 599 || n < 0 || n > NET_CAP || (n && !body)) return 0;
    char warn[320] = "";
    pthread_mutex_lock(&MU); Conn *c = accOf(rid); int r = 0;
    if (c && c->kind == K_REQ) {
        c->rst = status; c->rhead = headers ? sdup(headers) : NULL; c->rn = n;
        if (n) { c->rbody = malloc((size_t)n); memcpy(c->rbody, body, (size_t)n); }
        c->done = 1; r = 1; pthread_cond_broadcast(&CV);
        Conn *sv = c->tReady ? slotOf(c->srv, K_SRV) : NULL;
        if (sv) {   /* 받은 때부터 답할 때까지 (JB 코드의 차례를 기다린 시간 포함) */
            long long now = msNow(); int dt = (int)(now - c->tReady); if (dt < 0) dt = 0;
            if (!sv->lat) sv->lat = calloc(LAT_N, sizeof(int));
            sv->lat[sv->latAt] = dt; sv->latAt = (sv->latAt + 1) % LAT_N; if (sv->nlat < LAT_N) sv->nlat++;
            char path[160]; snprintf(path, sizeof path, "%s %s", c->method ? c->method : "", c->url ? c->url : ""); char *q = strchr(path, '?'); if (q) *q = 0;
            if (dt >= sv->slowMs) { sv->slowMs = dt; snprintf(sv->slowPath, sizeof sv->slowPath, "%s", path); }
            if (dt >= SLOW_WARN_MS && now - sv->warnAt >= 1000) { sv->warnAt = now; snprintf(warn, sizeof warn, "⚠ %s 처리 %dms — %dms 를 넘으면 그동안 다른 요청이 기다립니다 (zer.stats 의 p95Ms · slowPath)", path, dt, SLOW_WARN_MS); }
        }
    }
    pthread_mutex_unlock(&MU);
    if (warn[0]) { printf("%s\n", warn); fflush(stdout); }
    return r;
}
static int intCmp(const void *a, const void *b) { int x = *(const int *)a, y = *(const int *)b; return (x > y) - (x < y); }
/* 최근 요청 (1024 개까지) 의 평균 · 95번째 백분위 · 가장 느린 것 (ms) — 돌려주는 값 = 잰 요청 수 */
int jdh_srv_timing(int sid, int *avg, int *p95, int *slow, char *path, int pn) {
    *avg = *p95 = *slow = 0; if (path && pn > 0) path[0] = 0;
    pthread_mutex_lock(&MU); Conn *c = slotOf(sid, K_SRV); int n = c ? c->nlat : 0; int *v = n ? malloc(sizeof(int) * (size_t)n) : NULL;
    if (n) { memcpy(v, c->lat, sizeof(int) * (size_t)n); *slow = c->slowMs; if (path && pn > 0) snprintf(path, (size_t)pn, "%s", c->slowPath); }
    pthread_mutex_unlock(&MU);
    if (n) {
        long long sum = 0; for (int i = 0; i < n; i++) sum += v[i];
        qsort(v, (size_t)n, sizeof(int), intCmp); *avg = (int)(sum / n); *p95 = v[(n * 95 + 99) / 100 - 1];
    }
    free(v); return n;
}

/* ================= jdh.h 의 함수 ================= */
static int urlClean(const char *u) { for (; *u; u++) if ((unsigned char)*u < 32 || *u == 127) return 0; return 1; }   /* 주소에 줄바꿈 등이 있으면 머리를 끼워 넣을 수 있음 */
int jdh_http_request(const char *method, const char *url, const char *headers, const void *body, int n) {
    if (!url || !(startsWith(url, "http://") || startsWith(url, "https://")) || strlen(url) > 3900 || !urlClean(url) || n < 0 || n > NET_CAP) return 0;
    if (!method || !*method || strlen(method) > 12) return 0;
    pthread_mutex_lock(&MU);
    Conn *c = slotCount(0) < NET_CLI ? slotNew(K_HTTP) : NULL; int id = 0;
    if (c) {
        c->method = sdup(method); c->url = sdup(url); c->headers = sdup(headers); c->reqn = body ? n : 0;
        if (c->reqn) { c->req = malloc(c->reqn); memcpy(c->req, body, c->reqn); }
        id = c->id;
        if (!spawn(httpThread, c)) { slotFree(c); id = 0; }
    }
    pthread_mutex_unlock(&MU);
    return id;
}
int jdh_http_status(int id) { pthread_mutex_lock(&MU); Conn *c = slotOf(id, K_HTTP); int r = c ? c->status : 0; pthread_mutex_unlock(&MU); return r; }
int jdh_http_size(int id) { pthread_mutex_lock(&MU); Conn *c = slotOf(id, K_HTTP); int r = c && c->status > 0 ? c->blen : 0; pthread_mutex_unlock(&MU); return r; }
int jdh_http_read(int id, int offset, void *buf, int n) {
    pthread_mutex_lock(&MU); Conn *c = slotOf(id, K_HTTP); int k = 0;
    if (c && c->status > 0 && offset >= 0 && offset < c->blen && n > 0 && buf) { k = c->blen - offset < n ? c->blen - offset : n; memcpy(buf, c->body + offset, k); }
    pthread_mutex_unlock(&MU); return k;
}
void jdh_http_close(int id) {
    pthread_mutex_lock(&MU); Conn *c = slotOf(id, K_HTTP);
    if (c) { if (c->running) c->released = 1; else slotFree(c); }
    pthread_mutex_unlock(&MU);
}
int jdh_ws_open_proto(const char *url, const char *proto) {   /* 하위 프로토콜을 붙여 (Locmitt 의 MQTT 중계) — 라이브러리 기능 (jdh.h) 은 아님 */
    if (!url || !(startsWith(url, "ws://") || startsWith(url, "wss://")) || strlen(url) > 3900 || !urlClean(url) || (proto && (strlen(proto) > 100 || !urlClean(proto)))) return 0;
    pthread_mutex_lock(&MU);
    Conn *c = slotCount(0) < NET_CLI ? slotNew(K_WS) : NULL; int id = 0;
    if (c) { c->url = sdup(url); c->proto = proto && *proto ? sdup(proto) : NULL; c->rtt = -1; id = c->id; if (!spawn(wsThread, c)) { slotFree(c); id = 0; } }
    pthread_mutex_unlock(&MU);
    return id;
}
int jdh_ws_open(const char *url) { return jdh_ws_open_proto(url, NULL); }
int jdh_ws_state(int id) { pthread_mutex_lock(&MU); Conn *c = slotOf(id, K_WS); int r = c ? c->wstate : -1; pthread_mutex_unlock(&MU); return r; }
int jdh_ws_send(int id, const void *data, int n, int text) {
    if (n < 0 || n > NET_CAP || (n && !data)) return 0;
    pthread_mutex_lock(&MU); Conn *c = slotOf(id, K_WS); int r = c && c->wstate == 1 && (c->srv ? (c->sk != -1 && outPush(c, text ? 1 : 2, data, n, 0)) : wsSendRaw(c, data, n, text)); pthread_mutex_unlock(&MU); return r;   /* 서버 쪽은 큐에 넣기만 (게임 스레드가 막히지 않음) */
}
/* 서버 WebSocket 에 핑 (보낸 시각을 실어) · 마지막으로 잰 핑 (ms · -1 = 모름) — peer.c (zer.ping) 만 씀 · 라이브러리 기능 (jdh.h) 은 아님 */
int jdh_ws_ping(int id) {
    unsigned char b[8]; long long t = msNow(); for (int i = 7; i >= 0; i--) { b[i] = (unsigned char)(t & 255); t >>= 8; }
    pthread_mutex_lock(&MU); Conn *c = slotOf(id, K_WS); int r = c && c->srv && c->wstate == 1 && c->sk != -1 && outPush(c, 9, b, 8, 0); pthread_mutex_unlock(&MU); return r;
}
int jdh_ws_rtt(int id) { pthread_mutex_lock(&MU); Conn *c = slotOf(id, K_WS); int r = c ? c->rtt : -1; pthread_mutex_unlock(&MU); return r; }
int jdh_ws_peek(int id) { pthread_mutex_lock(&MU); Conn *c = slotOf(id, K_WS); int r = c && c->head ? c->head->n : -1; pthread_mutex_unlock(&MU); return r; }
int jdh_ws_recv(int id, void *buf, int n) {
    pthread_mutex_lock(&MU); Conn *c = slotOf(id, K_WS); int r = -1;
    if (c && c->head) {
        Msg *m = c->head; r = m->n;
        if (buf && n > 0) memcpy(buf, m->b, m->n < n ? m->n : n);
        c->head = m->next; if (!c->head) c->tail = NULL; c->qbytes -= m->n; free(m->b); free(m);
    }
    pthread_mutex_unlock(&MU); return r;
}
void jdh_ws_close(int id) {
    pthread_mutex_lock(&MU); Conn *c = slotOf(id, K_WS);
    if (c && c->srv) { if (c->running) { c->released = 1; if (c->sk != -1 && !outPush(c, 8, "\x03\xe8", 2, 1)) shutdown((sk_t)c->sk, 2); } else slotFree(c); }   /* close 틀을 보낸 뒤 쓰기 스레드가 닫음 */
    else if (c) { if (c->running) { c->released = 1; wsShut(c); } else slotFree(c); }
    pthread_mutex_unlock(&MU);
}
