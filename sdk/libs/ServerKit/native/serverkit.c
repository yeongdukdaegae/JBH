// ServerKit — 기본 서버 세팅 (C · .jbx): 프로젝트 폴더의 파일을 웹으로 내놓는 서버 (http · https) · 지키기
//   내보낸 HTML 게임 · 그림 · 소리를 같은 네트워크의 휴대폰 · 다른 PC 의 브라우저로 열게 함 (EXE · server.bat 에서만 · 웹은 포트를 못 엶)
//   sk.serve(8080, "www");                              http://이 PC 주소:8080/ → www/index.html
//   sk.serveTls(8443, "www", "cert.pfx", "비밀번호");     https (Windows · 인증서 .pfx)
//   sk.limit(1048576, 20);                              요청 본문 최대 바이트 · 보낸 곳마다 초당 새 접속 (0 = 기본 · 제한 없음)
//   값: sk.port (연 포트 · 0 = 못 엶) · sk.served (내놓은 파일 수) · sk.last ("GET /경로 상태")
#include "jdh.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int S, P, served; static char dir[256], last[600];

static const char *ctype(const char *p) {
    const char *e = strrchr(p, '.'); if (!e) return "application/octet-stream";
    static const char *T[][2] = {{".html", "text/html; charset=utf-8"}, {".htm", "text/html; charset=utf-8"}, {".js", "text/javascript; charset=utf-8"}, {".mjs", "text/javascript; charset=utf-8"},
        {".css", "text/css; charset=utf-8"}, {".json", "application/json; charset=utf-8"}, {".txt", "text/plain; charset=utf-8"}, {".svg", "image/svg+xml"},
        {".png", "image/png"}, {".jpg", "image/jpeg"}, {".jpeg", "image/jpeg"}, {".gif", "image/gif"}, {".webp", "image/webp"}, {".ico", "image/x-icon"},
        {".wav", "audio/wav"}, {".mp3", "audio/mpeg"}, {".ogg", "audio/ogg"}, {".m4a", "audio/mp4"}, {".ttf", "font/ttf"}, {".otf", "font/otf"}, {".woff2", "font/woff2"},
        {".wasm", "application/wasm"}, {".apk", "application/vnd.android.package-archive"}, {NULL, NULL}};
    for (int i = 0; T[i][0]; i++) { const char *a = T[i][0], *b = e; while (*a && *b && (*a == (*b | 0x20))) { a++; b++; } if (!*a && !*b) return T[i][1]; }
    return "application/octet-stream";
}
static void open_(int port, const char *d, const char *pfx, const char *pw) {
    if (S) jdh_srv_close(S);
    while (d[0] == '.' && d[1] == '/') d += 2;
    snprintf(dir, sizeof dir, "%s", d); size_t L = strlen(dir); while (L && (dir[L - 1] == '/' || dir[L - 1] == '\\')) dir[--L] = 0;
    S = pfx ? jdh_srv_listen_tls(port, 0, pfx, pw) : jdh_srv_listen(port, 0); P = S ? jdh_srv_port(S) : 0; served = 0;
    char m[400];
    if (!S) snprintf(m, sizeof m, "ServerKit: 포트 %d 을(를) 열지 못했습니다 (쓰는 중 · 인증서 · 웹에서는 못 엶)", port);
    else snprintf(m, sizeof m, "ServerKit: %s://이 PC 주소:%d/ → %s/ (index.html)", pfx ? "https" : "http", P, dir[0] ? dir : ".");
    jdh_log(m);
}
JDH_COMMAND(serve, int port, const char *d) { open_(port, d, NULL, NULL); }
JDH_COMMAND(serveTls, int port, const char *d, const char *pfx, const char *pw) { open_(port, d, pfx, pw); }
JDH_COMMAND(limit, int maxBytes, int perSec) { if (S) jdh_srv_limit(S, maxBytes, perSec); }
JDH_COMMAND(stop, void) { if (S) jdh_srv_close(S); S = 0; P = 0; }
JDH_VALUE(int, port) { return P; }
JDH_VALUE(int, served) { return served; }
JDH_VALUE(const char *, last) { return last; }

static void pdecode(char *s) {   /* %20 등 — 푼 뒤에 .. 을 검사 (%2e%2e 로 돌아가지 못하게) */
    char *w = s;
    for (char *r = s; *r; r++) {
        int h1, h2;
        if (*r == '%' && r[1] && r[2] && sscanf(r + 1, "%1x%1x", &h1, &h2) == 2) { *w++ = (char)(h1 * 16 + h2); r += 2; }
        else *w++ = *r;
    }
    *w = 0;
}
static void reply(int r, int st, const char *ct, const void *b, int n) {
    char h[200]; snprintf(h, sizeof h, "Content-Type: %s\nCache-Control: no-cache\nAccess-Control-Allow-Origin: *", ct);
    jdh_req_respond(r, st, h, b, n);
}
JDH_FRAME(dt) {
    (void)dt; if (!S) return;
    for (int r; (r = jdh_srv_next(S)); ) {
        char m[16] = "", path[1024] = "", f[1400]; jdh_req_info(r, JDH_REQ_METHOD, m, sizeof m); jdh_req_info(r, JDH_REQ_PATH, path, sizeof path);
        path[strcspn(path, "?#")] = 0; pdecode(path);
        int st;
        if (strcmp(m, "GET") && strcmp(m, "HEAD")) { st = 405; reply(r, st, "text/plain; charset=utf-8", "method not allowed", 18); }
        else if (strstr(path, "..") || strchr(path, '\\') || strchr(path, ':') || strlen(path) != strcspn(path, "\r\n")) { st = 400; reply(r, st, "text/plain; charset=utf-8", "bad path", 8); }   /* 폴더 밖 · 드라이브 경로 막음 */
        else {
            size_t pl = strlen(path);
            snprintf(f, sizeof f, "%s%s%s%s", dir, dir[0] ? "" : "", dir[0] ? path : path + 1, pl && path[pl - 1] == '/' ? "index.html" : "");
            int n = jdh_file_size(f);
            if (n < 0) { st = 404; reply(r, st, "text/plain; charset=utf-8", "not found", 9); }
            else {
                char *b = malloc(n > 0 ? (size_t)n : 1); int k = n > 0 ? jdh_file_read(f, b, n) : 0;
                st = 200; reply(r, st, ctype(f), b, strcmp(m, "HEAD") ? (k > 0 ? k : 0) : 0); free(b); served++;
            }
        }
        snprintf(last, sizeof last, "%s %s %d", m, path, st);
    }
}
JDH_STOP() { if (S) jdh_srv_close(S); S = 0; }
