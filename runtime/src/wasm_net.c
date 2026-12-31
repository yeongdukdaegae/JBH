/* wasm 판 (HTML · APK) 의 네트워크 — net.c 대신 · peer.c (Zerver) 가 쓰는 jdh_ws_* · jdh_http_* 를 JS (브라우저
 *   WebSocket · fetch) 로
 *   뜻은 net.c 와 같음: 기다리지 않음 (걸어 두고 상태를 물음) · 받은 메시지는 JS 쪽 줄에 쌓임 · 클라이언트의
 *     {"t":"pong"} 은 받은 자리에서 잼 (줄에 넣지 않음)
 *   서버 (jdh_srv_*) 는 브라우저에서 포트를 열 수 없어 늘 0 (웹 판과 같음)
 *   브라우저 규칙을 따름: HTTP 는 서버가 CORS 를 허용해야 응답을 읽음 · https 페이지에서는 http · ws 에 못 붙음
 */
#ifdef JB_WASM
#include <stddef.h>
#define NI(n) __attribute__((import_module("jbwn"), import_name(n)))
NI("ws_open") int jbwn_ws_open(const char *url);
NI("ws_open2") int jbwn_ws_open2(const char *url, const char *proto);
NI("ws_state") int jbwn_ws_state(int id);
NI("ws_send") int jbwn_ws_send(int id, const void *data, int n, int text);
NI("ws_peek") int jbwn_ws_peek(int id);
NI("ws_recv") int jbwn_ws_recv(int id, void *buf, int n);
NI("ws_close") void jbwn_ws_close(int id);
NI("ws_rtt") int jbwn_ws_rtt(int id);
NI("http_request")
int jbwn_http_request(const char *method, const char *url, const char *headers, const void *body, int n);
NI("http_status") int jbwn_http_status(int id);
NI("http_size") int jbwn_http_size(int id);
NI("http_read") int jbwn_http_read(int id, int offset, void *buf, int n);
NI("http_close") void jbwn_http_close(int id);

int jdh_ws_open(const char *url) { return jbwn_ws_open(url); }

int jdh_ws_open_proto(const char *url, const char *proto) {
    return jbwn_ws_open2(url, proto);
} /* Locmitt 의 MQTT 중계 */

int jdh_ws_state(int id) { return jbwn_ws_state(id); }

int jdh_ws_send(int id, const void *data, int n, int text) { return jbwn_ws_send(id, data, n, text); }

int jdh_ws_peek(int id) { return jbwn_ws_peek(id); }

int jdh_ws_recv(int id, void *buf, int n) { return jbwn_ws_recv(id, buf, n); }

void jdh_ws_close(int id) { jbwn_ws_close(id); }

int jdh_ws_ping(int id) {
    (void)id;
    return 0;
} /* 서버 쪽 핑 틀 — 브라우저 WebSocket 은 보낼 수 없음 (클라이언트는 peer.c 가 {"t":"ping"} 규약으로) */

int jdh_ws_rtt(int id) { return jbwn_ws_rtt(id); }

int jdh_http_request(const char *method, const char *url, const char *headers, const void *body, int n) {
    return jbwn_http_request(method, url, headers, body, n);
}

int jdh_http_status(int id) { return jbwn_http_status(id); }

int jdh_http_size(int id) { return jbwn_http_size(id); }

int jdh_http_read(int id, int offset, void *buf, int n) { return jbwn_http_read(id, offset, buf, n); }

void jdh_http_close(int id) { jbwn_http_close(id); }

int jdh_srv_listen(int port, int flags) {
    (void)port;
    (void)flags;
    return 0;
}

int jdh_srv_listen_tls(int port, int flags, const char *pfx, const char *pw) {
    (void)port;
    (void)flags;
    (void)pfx;
    (void)pw;
    return 0;
}

int jdh_srv_limit(int sid, int max_bytes, int per_sec) {
    (void)sid;
    (void)max_bytes;
    (void)per_sec;
    return 0;
}

int jdh_srv_ws(int sid) {
    (void)sid;
    return 0;
}

int jdh_srv_next(int sid) {
    (void)sid;
    return 0;
}

void jdh_srv_close(int sid) { (void)sid; }

int jdh_srv_cors(int sid, const char *origins) {
    (void)sid;
    (void)origins;
    return 0;
}

int jdh_srv_serve(int sid, const char *pre, const char *disk, int nf, const char *const *rels,
                  const unsigned char *const *bufs, const size_t *lens) {
    (void)sid;
    (void)pre;
    (void)disk;
    (void)nf;
    (void)rels;
    (void)bufs;
    (void)lens;
    return 0;
}

long long jdh_srv_static_count(int sid) {
    (void)sid;
    return 0;
}

int jdh_srv_timing(int sid, int *avg, int *p95, int *slow, char *path, int pn) {
    (void)sid;
    *avg = *p95 = *slow = 0;
    if (path && pn > 0) path[0] = 0;
    return 0;
}

int jdh_srv_tls_reloads(int sid) {
    (void)sid;
    return 0;
}

int jdh_req_info(int id, int what, char *out, int n) {
    (void)id;
    (void)what;
    if (out && n > 0) out[0] = 0;
    return -1;
}

int jdh_req_respond(int rid, int status, const char *headers, const void *body, int n) {
    (void)rid;
    (void)status;
    (void)headers;
    (void)body;
    (void)n;
    return 0;
}

int jdh_req_size(int rid) {
    (void)rid;
    return -1;
}

int jdh_req_read(int rid, int offset, void *buf, int n) {
    (void)rid;
    (void)offset;
    (void)buf;
    (void)n;
    return -1;
}
#endif
