/* Locmitt 의 UPnP (EXE 만 · 0.9.1a) — 방장이 공유기에 포트를 열어 달라고 요청 → 인터넷에서도 일련번호로 들어옴 (lm.netSerial)
 *   SSDP (239.255.255.250:1900) 로 공유기 (InternetGatewayDevice) 를 찾고 · 설명 XML 의 WANIPConnection / WANPPPConnection 에
 *   SOAP AddPortMapping (TCP · 같은 포트 · 2시간 · 안 되면 영구) → GetExternalIPAddress · 방을 닫으면 DeletePortMapping
 *   공유기가 UPnP 를 꺼 두었거나 · 바깥 주소가 사설 (공유기 뒤에 또 공유기 · 통신사 NAT) 이면 0 (일련번호는 같은 네트워크 전용 그대로)
 *   시험: JDH_LOCMITT_UPNP = 설명 XML 주소 (SSDP 를 건너뜀 · tests/upnp_fake.js) */
#ifndef JB_WASM
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define CLOSES closesocket
#define BADS INVALID_SOCKET
#else
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/time.h>
typedef int sock_t;
#define CLOSES close
#define BADS (-1)
#endif

static void stimeout(sock_t s, int ms) {
#ifdef _WIN32
    DWORD t = (DWORD)ms; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof t); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&t, sizeof t);
#else
    struct timeval t = { ms / 1000, (ms % 1000) * 1000 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
#endif
}
static void wsInit(void) {
#ifdef _WIN32
    static int done; if (!done) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); done = 1; }
#endif
}
static const char *ci(const char *h, const char *n) {   /* 대소문자 없이 찾기 */
    size_t L = strlen(n);
    for (; *h; h++) { size_t i = 0; while (i < L && h[i] && tolower((unsigned char)h[i]) == tolower((unsigned char)n[i])) i++; if (i == L) return h; }
    return NULL;
}
/* "http://호스트:포트/길" → 나눔 */
static int urlSplit(const char *u, char *host, int hn, int *port, char *path, int pn) {
    if (strncmp(u, "http://", 7)) return 0; u += 7;
    const char *sl = strchr(u, '/'), *co = strchr(u, ':'); if (co && sl && co > sl) co = NULL;
    size_t hl = co ? (size_t)(co - u) : sl ? (size_t)(sl - u) : strlen(u); if (hl >= (size_t)hn) return 0;
    memcpy(host, u, hl); host[hl] = 0; *port = co ? atoi(co + 1) : 80;
    snprintf(path, (size_t)pn, "%s", sl ? sl : "/"); return *port > 0;
}
/* 짧은 HTTP (1.0 · 연결을 닫을 때까지 읽음) — 본문 (malloc) · 실패 NULL */
static char *http(const char *url, const char *method, const char *soapAction, const char *body, int *status) {
    char host[256], path[1024]; int port; if (!urlSplit(url, host, sizeof host, &port, path, sizeof path)) return NULL;
    struct addrinfo hints, *ai = NULL; memset(&hints, 0, sizeof hints); hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    char ps[16]; snprintf(ps, sizeof ps, "%d", port); if (getaddrinfo(host, ps, &hints, &ai) || !ai) return NULL;
    sock_t s = socket(AF_INET, SOCK_STREAM, 0); if (s == BADS) { freeaddrinfo(ai); return NULL; }
    stimeout(s, 3000);
    if (connect(s, ai->ai_addr, (int)ai->ai_addrlen)) { CLOSES(s); freeaddrinfo(ai); return NULL; }
    freeaddrinfo(ai);
    int bl = body ? (int)strlen(body) : 0; char *req = malloc((size_t)bl + 1024);
    int n;
    n = snprintf(req, (size_t)bl + 1024, "%s %s HTTP/1.0\r\nHost: %s:%d\r\nConnection: close\r\n", method, path, host, port);
    if (soapAction) n += snprintf(req + n, (size_t)bl + 1024 - n, "SOAPAction: \"%s\"\r\n", soapAction);
    if (body) n += snprintf(req + n, (size_t)bl + 1024 - n, "Content-Type: text/xml; charset=\"utf-8\"\r\nContent-Length: %d\r\n", bl);
    n += snprintf(req + n, (size_t)bl + 1024 - n, "\r\n%s", body ? body : "");
    int sent = 0; while (sent < n) { int k = (int)send(s, req + sent, n - sent, 0); if (k <= 0) break; sent += k; }
    free(req);
    size_t cap = 8192, len = 0; char *buf = malloc(cap);
    for (;;) { if (len + 4096 > cap) { cap *= 2; if (cap > (1u << 20)) break; buf = realloc(buf, cap); } int k = (int)recv(s, buf + len, 4096, 0); if (k <= 0) break; len += (size_t)k; }
    CLOSES(s); buf[len] = 0;
    int st = 0; sscanf(buf, "HTTP/%*s %d", &st); if (status) *status = st;
    char *b = strstr(buf, "\r\n\r\n"); if (!b) { free(buf); return NULL; }
    char *o = strdup(b + 4); free(buf); return o;
}
/* SSDP 로 공유기의 설명 XML 주소 */
static int ssdp(char *loc, int n) {
    sock_t s = socket(AF_INET, SOCK_DGRAM, 0); if (s == BADS) return 0;
    stimeout(s, 700);
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(1900); a.sin_addr.s_addr = inet_addr("239.255.255.250");
    const char *sts[] = { "urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2" };
    int found = 0;
    for (int round = 0; round < 3 && !found; round++) {
        for (int k = 0; k < 3; k++) { char m[400]; int ml = snprintf(m, sizeof m, "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: %s\r\n\r\n", sts[k]); sendto(s, m, ml, 0, (struct sockaddr *)&a, sizeof a); }
        for (int t = 0; t < 4 && !found; t++) {
            char r[2048]; int k = (int)recv(s, r, sizeof r - 1, 0); if (k <= 0) break; r[k] = 0;
            const char *l = ci(r, "\nLOCATION:"); if (!l) continue; l += 10; while (*l == ' ') l++;
            size_t L = strcspn(l, "\r\n"); if (L >= (size_t)n) continue; memcpy(loc, l, L); loc[L] = 0; found = 1;
        }
    }
    CLOSES(s); return found;
}
/* 설명 XML 에서 WAN 연결 서비스 · controlURL */
static int findCtl(const char *desc, const char *loc, char *ctl, int cn, char *svc, int sn) {
    const char *p = desc, *types[] = { "WANIPConnection:", "WANPPPConnection:" };
    for (int t = 0; t < 2; t++) {
        const char *q = strstr(p, types[t]); if (!q) continue;
        const char *b = q; while (b > p && strncmp(b, "<serviceType>", 13)) b--;
        const char *e = strstr(q, "</serviceType>"); if (!e || strncmp(b, "<serviceType>", 13)) continue;
        snprintf(svc, (size_t)sn, "%.*s", (int)(e - b - 13), b + 13);
        const char *c = strstr(e, "<controlURL>"), *ce = c ? strstr(c, "</controlURL>") : NULL; if (!c || !ce) continue;
        char rel[512]; snprintf(rel, sizeof rel, "%.*s", (int)(ce - c - 12), c + 12);
        if (!strncmp(rel, "http://", 7)) snprintf(ctl, (size_t)cn, "%s", rel);
        else { const char *h = strchr(loc + 7, '/'); int hl = h ? (int)(h - loc) : (int)strlen(loc); snprintf(ctl, (size_t)cn, "%.*s%s%s", hl, loc, rel[0] == '/' ? "" : "/", rel); }
        return 1;
    }
    return 0;
}
static char *soap(const char *ctl, const char *svc, const char *act, const char *args, int *st) {
    char *body = malloc(strlen(args) + 1024); char sa[300];
    sprintf(body, "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>\r\n", act, svc, args, act);
    snprintf(sa, sizeof sa, "%s#%s", svc, act);
    char *r = http(ctl, "POST", sa, body, st); free(body); return r;
}
static char CTL[600], SVC[160]; static int MAPPED_PORT;
static int pubIp(unsigned a) { unsigned b0 = a >> 24, b1 = (a >> 16) & 255; return !(b0 == 10 || b0 == 127 || b0 == 0 || (b0 == 172 && (b1 & 0xf0) == 16) || (b0 == 192 && b1 == 168) || (b0 == 169 && b1 == 254) || (b0 == 100 && (b1 & 0xc0) == 64) || b0 >= 224); }
/* 공유기에 port 를 엶 (lan = 이 PC 의 같은 네트워크 주소) → 바깥 주소 (호스트 순서 · 0 = 실패) · why = 실패 까닭 (짧게) */
unsigned upnp_map(int port, const char *lan, char *why, int wn) {
    wsInit(); if (wn > 0) why[0] = 0;
    char loc[600]; const char *e = getenv("JDH_LOCMITT_UPNP");
    if (e && *e) snprintf(loc, sizeof loc, "%s", e); else if (!ssdp(loc, sizeof loc)) { snprintf(why, (size_t)wn, "UPnP 공유기를 찾지 못함"); return 0; }
    int st = 0; char *desc = http(loc, "GET", NULL, NULL, &st);
    if (!desc || !findCtl(desc, loc, CTL, sizeof CTL, SVC, sizeof SVC)) { free(desc); snprintf(why, (size_t)wn, "공유기가 포트 열기를 지원하지 않음"); return 0; }
    free(desc);
    char args[700]; char *r;
    for (int lease = 7200; ; lease = 0) {
        snprintf(args, sizeof args, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>TCP</NewProtocol><NewInternalPort>%d</NewInternalPort><NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>Locmitt</NewPortMappingDescription><NewLeaseDuration>%d</NewLeaseDuration>", port, port, lan, lease);
        r = soap(CTL, SVC, "AddPortMapping", args, &st);
        if (st == 200) { free(r); break; }
        int only = r && strstr(r, "725"); free(r);   /* 725 = 영구만 됨 */
        if (lease && only) continue;
        snprintf(why, (size_t)wn, "공유기가 포트를 열어 주지 않음 (%d)", st); return 0;
    }
    MAPPED_PORT = port;
    r = soap(CTL, SVC, "GetExternalIPAddress", "", &st);
    const char *x = r ? strstr(r, "<NewExternalIPAddress>") : NULL; unsigned a = 0;
    if (x) { unsigned b0, b1, b2, b3; if (sscanf(x + 22, "%u.%u.%u.%u", &b0, &b1, &b2, &b3) == 4 && b0 < 256 && b1 < 256 && b2 < 256 && b3 < 256) a = b0 << 24 | b1 << 16 | b2 << 8 | b3; }
    free(r);
    if (!a || !pubIp(a)) { snprintf(why, (size_t)wn, "공유기의 바깥 주소가 사설 주소임 (공유기 뒤에 또 공유기 · 통신사 NAT)"); return 0; }
    return a;
}
void upnp_unmap(void) {
    if (!MAPPED_PORT || !CTL[0]) return;
    char args[300]; int st; snprintf(args, sizeof args, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>TCP</NewProtocol>", MAPPED_PORT);
    free(soap(CTL, SVC, "DeletePortMapping", args, &st)); MAPPED_PORT = 0;
}
#endif
