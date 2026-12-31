/* 사용자 라이브러리 (JDH) 의 네트워크 — "network" (에디터의 JBX_BOOT 의 NET 과 같은 뜻) · "server" (EXE 에서만)
 *   HTTP 요청 · WebSocket. 모두 기다리지 않음: 요청을 걸어 두고 다음 프레임 · 명령에서 상태를 물어봄.
 *   Windows: WinHTTP (http · https · ws · wss).  리눅스: 소켓 + 시스템 OpenSSL (ossl.h · 실행 중에 불러 씀 · 없으면
 *     https · wss 만 안 됨).
 *   한도: 동시에 64개 · 응답 본문과 WebSocket 에 쌓인 메시지는 16MB 까지.
 *   서버 (jdh_srv_*): 소켓 (Windows 는 Winsock) 으로 한 포트에서 HTTP 와 WebSocket 을 받음 · 접속마다 스레드 하나 ·
 *     TLS = Windows SChannel · 리눅스 OpenSSL (.pfx).
 *     서버 8개 · 받은 접속 192개 · 요청은 답하면 연결을 닫음 (Connection: close) · 30초 안에 답하지 않으면 503.
 */
#include "net/n1_client.c" /* http · ws 요청 (받는 쪽) */
#ifdef _WIN32
typedef SOCKET sk_t;
#define SK_BAD INVALID_SOCKET
#define skClose closesocket
#define SK_NOSIG 0
typedef int sklen_t;

static int skInit(void) {
    static int ok;
    if (!ok) {
        WSADATA w;
        ok = WSAStartup(MAKEWORD(2, 2), &w) == 0;
    }
    return ok;
}

static void skTimeout(sk_t s, int ms) {
    DWORD t = (DWORD)ms;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof t);
}

static void skSndTimeout(sk_t s, int ms) {
    DWORD t = (DWORD)ms;
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&t, sizeof t);
}

static int skTimedOut(void) {
    int e = WSAGetLastError();
    return e == WSAETIMEDOUT || e == WSAEWOULDBLOCK;
}

static void skSleep(int ms) { Sleep((DWORD)ms); }
#else
typedef int sk_t;
#define SK_BAD (-1)
#define skClose close
#define SK_NOSIG MSG_NOSIGNAL
typedef socklen_t sklen_t;

static int skInit(void) { return 1; }

static void skTimeout(sk_t s, int ms) {
    struct timeval t = {ms / 1000, (ms % 1000) * 1000};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
}

static void skSndTimeout(sk_t s, int ms) {
    struct timeval t = {ms / 1000, (ms % 1000) * 1000};
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
}

static int skTimedOut(void) { return errno == EAGAIN || errno == EWOULDBLOCK; }

static void skSleep(int ms) {
    struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&t, NULL);
}
#endif
#include "net/n2_tls.c" /* 소켓 · TLS */
#include "net/n3_request.c" /* 서버: WebSocket 틀 · 한도 · 요청 머리 검사 · 공개 폴더 */
#include "net/n4_server.c" /* 서버: 연결 하나 처리 · 접속 받기 */
#include "net/n5_api.c" /* 서버와 요청의 바깥 창구 (jdh_srv_* · jdh_http_*) */
