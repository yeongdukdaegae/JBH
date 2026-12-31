/* 공유기 포트 열기 (UPnP IGD) — PortBreaker (jdh port · 서버 "upnp": true · 0.9.2) 와 Locmitt (EXE 만 · 0.9.1a) 가 같이 씀
 * Locmitt:  — 방장이 공유기에 포트를 열어 달라고 요청 → 인터넷에서도 일련번호로 들어옴 (lm.netSerial)
 *   SSDP (239.255.255.250:1900) 로 공유기 (InternetGatewayDevice) 를 찾고 · 설명 XML 의 WANIPConnection / WANPPPConnection 에
 *   SOAP AddPortMapping (TCP · 같은 포트 · 2시간 · 안 되면 영구) → GetExternalIPAddress · 방을 닫으면 DeletePortMapping
 *   공유기가 UPnP 를 꺼 두었거나 · 바깥 주소가 사설 (공유기 뒤에 또 공유기 · 통신사 NAT) 이면 0 (일련번호는 같은
 *     네트워크 전용 그대로)
 *   시험: JDH_UPNP (= 예전 JDH_LOCMITT_UPNP) = 설명 XML 주소 (SSDP 를 건너뜀 · tests/upnp_fake.js) · JDH_PORT_STUN =
 *     STUN 주소 (tests/stun_fake.js) */
#ifndef JB_WASM
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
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
    DWORD t = (DWORD)ms;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof t);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&t, sizeof t);
#else
    struct timeval t = {ms / 1000, (ms % 1000) * 1000};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
#endif
}

static void wsInit(void) {
#ifdef _WIN32
    static int done;
    if (!done) {
        WSADATA w;
        WSAStartup(MAKEWORD(2, 2), &w);
        done = 1;
    }
#endif
}

static const char *ci(const char *h, const char *n) { /* 대소문자 없이 찾기 */
    size_t L = strlen(n);
    for (; *h; h++) {
        size_t i = 0;
        while (i < L && h[i] && tolower((unsigned char)h[i]) == tolower((unsigned char)n[i])) i++;
        if (i == L) return h;
    }
    return NULL;
}

/* "http://호스트:포트/길" → 나눔 */
static int urlSplit(const char *u, char *host, int hn, int *port, char *path, int pn) {
    if (strncmp(u, "http://", 7)) return 0;
    u += 7;
    const char *sl = strchr(u, '/'), *co = strchr(u, ':');
    if (co && sl && co > sl) co = NULL;
    size_t hl = co ? (size_t)(co - u) : sl ? (size_t)(sl - u) : strlen(u);
    if (hl >= (size_t)hn) return 0;
    memcpy(host, u, hl);
    host[hl] = 0;
    *port = co ? atoi(co + 1) : 80;
    snprintf(path, (size_t)pn, "%s", sl ? sl : "/");
    return *port > 0;
}

/* 짧은 HTTP (연결을 닫을 때까지 읽음) — 본문 (malloc) · 실패 NULL */
static char *http(const char *url, const char *method, const char *soapAction, const char *body, int *status) {
    char host[256], path[1024];
    int port;
    if (!urlSplit(url, host, sizeof host, &port, path, sizeof path)) return NULL;
    struct addrinfo hints, *ai = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    char ps[16];
    snprintf(ps, sizeof ps, "%d", port);
    if (getaddrinfo(host, ps, &hints, &ai) || !ai) return NULL;
    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == BADS) {
        freeaddrinfo(ai);
        return NULL;
    }
    stimeout(s, 3000);
    if (connect(s, ai->ai_addr, (int)ai->ai_addrlen)) {
        CLOSES(s);
        freeaddrinfo(ai);
        return NULL;
    }
    freeaddrinfo(ai);
    int bl = body ? (int)strlen(body) : 0;
    char *req = malloc((size_t)bl + 1024);
    int n;
    n = snprintf(req, (size_t)bl + 1024, "%s %s HTTP/1.0\r\nHost: %s:%d\r\nConnection: close\r\n", method, path, host,
                 port);
    if (soapAction) n += snprintf(req + n, (size_t)bl + 1024 - n, "SOAPAction: \"%s\"\r\n", soapAction);
    if (body)
        n += snprintf(req + n, (size_t)bl + 1024 - n,
                      "Content-Type: text/xml; charset=\"utf-8\"\r\nContent-Length: %d\r\n", bl);
    n += snprintf(req + n, (size_t)bl + 1024 - n, "\r\n%s", body ? body : "");
    int sent = 0;
    while (sent < n) {
        int k = (int)send(s, req + sent, n - sent, 0);
        if (k <= 0) break;
        sent += k;
    }
    free(req);
    size_t cap = 8192, len = 0;
    char *buf = malloc(cap + 1);
    for (;;) {
        if (len + 4096 > cap) {
            cap *= 2;
            if (cap > (1u << 20)) break;
            buf = realloc(buf, cap + 1);
        }
        int k = (int)recv(s, buf + len, 4096, 0);
        if (k <= 0) break;
        len += (size_t)k;
    }
    CLOSES(s);
    buf[len] = 0;
    int st = 0;
    sscanf(buf, "HTTP/%*s %d", &st);
    if (status) *status = st;
    char *b = strstr(buf, "\r\n\r\n");
    if (!b) {
        free(buf);
        return NULL;
    }
    char *o = strdup(b + 4);
    free(buf);
    return o;
}

/* SSDP 로 공유기의 설명 XML 주소 */
static int ssdp(char *loc, int n) {
    sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == BADS) return 0;
    stimeout(s, 700);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(1900);
    a.sin_addr.s_addr = inet_addr("239.255.255.250");
    const char *sts[] = {"urn:schemas-upnp-org:device:InternetGatewayDevice:1",
                         "urn:schemas-upnp-org:service:WANIPConnection:1",
                         "urn:schemas-upnp-org:device:InternetGatewayDevice:2"};
    int found = 0;
    for (int round = 0; round < 3 && !found; round++) {
        for (int k = 0; k < 3; k++) {
            char m[400];
            int ml = snprintf(
                m, sizeof m,
                "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: %s\r\n\r\n",
                sts[k]);
            sendto(s, m, ml, 0, (struct sockaddr *)&a, sizeof a);
        }
        for (int t = 0; t < 4 && !found; t++) {
            char r[2048];
            int k = (int)recv(s, r, sizeof r - 1, 0);
            if (k <= 0) break;
            r[k] = 0;
            const char *l = ci(r, "\nLOCATION:");
            if (!l) continue;
            l += 10;
            while (*l == ' ') l++;
            size_t L = strcspn(l, "\r\n");
            if (L >= (size_t)n) continue;
            memcpy(loc, l, L);
            loc[L] = 0;
            found = 1;
        }
    }
    CLOSES(s);
    return found;
}

/* 설명 XML 에서 WAN 연결 서비스 · controlURL */
static int findCtl(const char *desc, const char *loc, char *ctl, int cn, char *svc, int sn) {
    const char *p = desc, *types[] = {"WANIPConnection:", "WANPPPConnection:"};
    for (int t = 0; t < 2; t++) {
        const char *q = strstr(p, types[t]);
        if (!q) continue;
        const char *b = q;
        while (b > p && strncmp(b, "<serviceType>", 13)) b--;
        const char *e = strstr(q, "</serviceType>");
        if (!e || strncmp(b, "<serviceType>", 13)) continue;
        snprintf(svc, (size_t)sn, "%.*s", (int)(e - b - 13), b + 13);
        const char *c = strstr(e, "<controlURL>"), *ce = c ? strstr(c, "</controlURL>") : NULL;
        if (!c || !ce) continue;
        char rel[512];
        snprintf(rel, sizeof rel, "%.*s", (int)(ce - c - 12), c + 12);
        if (!strncmp(rel, "http://", 7)) snprintf(ctl, (size_t)cn, "%s", rel);
        else {
            const char *h = strchr(loc + 7, '/');
            int hl = h ? (int)(h - loc) : (int)strlen(loc);
            snprintf(ctl, (size_t)cn, "%.*s%s%s", hl, loc, rel[0] == '/' ? "" : "/", rel);
        }
        return 1;
    }
    return 0;
}

static char *soap(const char *ctl, const char *svc, const char *act, const char *args, int *st) {
    char *body = malloc(strlen(args) + 1024);
    char sa[300];
    sprintf(body,
            "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
            "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s "
            "xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>\r\n",
            act, svc, args, act);
    snprintf(sa, sizeof sa, "%s#%s", svc, act);
    char *r = http(ctl, "POST", sa, body, st);
    free(body);
    return r;
}

/* ---- PortBreaker 코어 (jdh port · 서버 자동 열기 "upnp": true · Locmitt 가 같이 씀) ---- */
#include "upnp.h"

static int xget(const char *r, const char *tag, char *out, int n) { /* <tag>값</tag> */
    if (n > 0) out[0] = 0;
    if (!r) return 0;
    char o[80];
    snprintf(o, sizeof o, "<%s>", tag);
    const char *a = strstr(r, o);
    if (!a) {
        snprintf(o, sizeof o, "<%s/>", tag);
        return strstr(r, o) != NULL;
    }
    a += strlen(o);
    const char *e = strchr(a, '<');
    if (!e) return 0;
    int L = (int)(e - a);
    if (L >= n) L = n - 1;
    memcpy(out, a, (size_t)L);
    out[L] = 0;
    return 1;
}

static int soapErr(const char *r) {
    char b[16];
    return xget(r, "errorCode", b, sizeof b) ? atoi(b) : 0;
}

/* 0 = 공인 · 1 = 사설 (집 안) · 2 = 통신사 NAT (100.64/10) · 3 = 이 PC · 연결 없음 · -1 = 주소 아님 */
int pb_ip_kind(const char *s) {
    unsigned b[4];
    if (!s || sscanf(s, "%u.%u.%u.%u", &b[0], &b[1], &b[2], &b[3]) != 4 || b[0] > 255 || b[1] > 255 || b[2] > 255 ||
        b[3] > 255)
        return -1;
    if (b[0] == 100 && (b[1] & 0xc0) == 64) return 2;
    if (b[0] == 127 || b[0] == 0 || (b[0] == 169 && b[1] == 254) || b[0] >= 224) return 3;
    if (b[0] == 10 || (b[0] == 172 && (b[1] & 0xf0) == 16) || (b[0] == 192 && b[1] == 168)) return 1;
    return 0;
}

/* 공유기 찾기: 설명 XML 주소 (시험: JDH_UPNP · 예전 이름 JDH_LOCMITT_UPNP) → WAN 연결 서비스 · 이 PC 의 같은 네트워크 주소 */
int pb_find(PbGw *g, char *why, int wn) {
    wsInit();
    memset(g, 0, sizeof *g);
    if (wn > 0) why[0] = 0;
    const char *e = getenv("JDH_UPNP");
    if (!e || !*e) e = getenv("JDH_LOCMITT_UPNP");
    if (e && *e) snprintf(g->loc, sizeof g->loc, "%s", e);
    else if (!ssdp(g->loc, sizeof g->loc)) {
        snprintf(why, (size_t)wn, "UPnP 공유기를 찾지 못함 (공유기 설정에서 UPnP 가 꺼져 있거나 지원하지 않음)");
        return 0;
    }
    int st = 0;
    char *desc = http(g->loc, "GET", NULL, NULL, &st);
    if (!desc || !findCtl(desc, g->loc, g->ctl, sizeof g->ctl, g->svc, sizeof g->svc)) {
        free(desc);
        snprintf(why, (size_t)wn, "공유기가 포트 열기 (WANIPConnection) 를 지원하지 않음");
        return 0;
    }
    free(desc);
    char host[256], path[8];
    int port;
    urlSplit(g->loc, host, sizeof host, &port, path, sizeof path);
    snprintf(g->gw, sizeof g->gw, "%s", host);
    /* 이 PC 의 주소 = 공유기 쪽으로 UDP 를 "연결" 해 본 내 주소 (보내지는 않음) */
    struct addrinfo hints, *ai = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    char ps[16];
    snprintf(ps, sizeof ps, "%d", port);
    if (!getaddrinfo(host, ps, &hints, &ai) && ai) {
        sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
        if (s != BADS) {
            if (!connect(s, ai->ai_addr, (int)ai->ai_addrlen)) {
                struct sockaddr_in m;
                socklen_t ml = sizeof m;
                if (!getsockname(s, (struct sockaddr *)&m, &ml)) inet_ntop(AF_INET, &m.sin_addr, g->lan, sizeof g->lan);
            }
            CLOSES(s);
        }
        freeaddrinfo(ai);
    }
    const char *lv = getenv("JDH_LOCMITT_LAN");
    if (lv && *lv) snprintf(g->lan, sizeof g->lan, "%s", lv);
    return 1;
}

/* 포트 열기 — lease 초 (0 = 영구 · 공유기가 임대를 못 받으면 (725) 영구로) · *used = 실제 임대 */
int pb_add(PbGw *g, const char *proto, int port, const char *lan, const char *desc, int lease, int *used, char *why,
           int wn) {
    char args[900];
    int st = 0;
    if (wn > 0) why[0] = 0;
    for (;;) {
        snprintf(args, sizeof args,
                 "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>%s</NewProtocol><Ne"
                 "wInternalPort>%d</NewInternalPort><NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled"
                 "><NewPortMappingDescription>%s</NewPortMappingDescription><NewLeaseDuration>%d</NewLeaseDuration>",
                 port, proto, port, lan, desc, lease);
        char *r = soap(g->ctl, g->svc, "AddPortMapping", args, &st);
        int ec = soapErr(r);
        free(r);
        if (st == 200) {
            if (used) *used = lease;
            return 1;
        }
        if (lease && ec == 725) {
            lease = 0;
            continue;
        } /* 725 = 영구만 됨 */
        if (ec == 718) snprintf(why, (size_t)wn, "그 포트는 이미 다른 기기 (또는 다른 프로그램) 에 열려 있음 (718)");
        else if (ec == 606 || st == 401)
            snprintf(why, (size_t)wn, "공유기가 포트 열기를 허락하지 않음 (UPnP 가 읽기 전용 · 606)");
        else if (ec) snprintf(why, (size_t)wn, "공유기가 포트를 열어 주지 않음 (오류 %d)", ec);
        else snprintf(why, (size_t)wn, "공유기가 포트를 열어 주지 않음 (HTTP %d)", st);
        return 0;
    }
}

int pb_del(PbGw *g, const char *proto, int port) {
    char args[300];
    int st = 0;
    snprintf(args, sizeof args,
             "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>%s</NewProtocol>", port,
             proto);
    free(soap(g->ctl, g->svc, "DeletePortMapping", args, &st));
    return st == 200;
}

/* 그 포트에 열린 포워딩 (GetSpecificPortMappingEntry) — 없으면 0 */
int pb_get(PbGw *g, const char *proto, int port, PbEntry *e) {
    char args[300], b[32];
    int st = 0;
    memset(e, 0, sizeof *e);
    snprintf(args, sizeof args,
             "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>%s</NewProtocol>", port,
             proto);
    char *r = soap(g->ctl, g->svc, "GetSpecificPortMappingEntry", args, &st);
    int ok = st == 200 && r && xget(r, "NewInternalClient", e->client, sizeof e->client);
    if (ok) {
        e->ext = port;
        snprintf(e->proto, sizeof e->proto, "%s", proto);
        xget(r, "NewInternalPort", b, sizeof b);
        e->in = atoi(b);
        xget(r, "NewEnabled", b, sizeof b);
        e->enabled = atoi(b);
        xget(r, "NewPortMappingDescription", e->desc, sizeof e->desc);
        xget(r, "NewLeaseDuration", b, sizeof b);
        e->lease = atoi(b);
    }
    free(r);
    return ok;
}

/* 이 PC 의 기본 게이트웨이 (공유기 관리 페이지) — UPnP 가 없어도 (Windows = iphlpapi 를 그때 불러옴 · 리눅스 =
 * /proc/net/route) */
int pb_gateway(char *out, int n) {
    if (n > 0) out[0] = 0;
#ifdef _WIN32
    typedef DWORD(WINAPI * GBR)(DWORD, DWORD, PMIB_IPFORWARDROW);
    HMODULE m = LoadLibraryA("iphlpapi.dll");
    GBR f = m ? (GBR)(void *)GetProcAddress(m, "GetBestRoute") : NULL;
    MIB_IPFORWARDROW row;
    memset(&row, 0, sizeof row);
    if (f && f(inet_addr("8.8.8.8"), 0, &row) == 0 && row.dwForwardNextHop) {
        struct in_addr a;
        a.s_addr = row.dwForwardNextHop;
        snprintf(out, (size_t)n, "%s", inet_ntoa(a));
        return 1;
    }
    return 0;
#else
    FILE *f = fopen("/proc/net/route", "r");
    if (!f) return 0;
    char ln[256];
    int ok = 0;
    while (fgets(ln, sizeof ln, f)) {
        char ifn[64];
        unsigned dst, gw;
        if (sscanf(ln, "%63s %x %x", ifn, &dst, &gw) == 3 && dst == 0 && gw) {
            struct in_addr a;
            a.s_addr = gw;
            snprintf(out, (size_t)n, "%s", inet_ntoa(a));
            ok = 1;
            break;
        }
    }
    fclose(f);
    return ok;
#endif
}

int pb_extip(PbGw *g, char *out, int n) {
    int st = 0;
    char *r = soap(g->ctl, g->svc, "GetExternalIPAddress", "", &st);
    int ok = st == 200 && xget(r, "NewExternalIPAddress", out, n) && pb_ip_kind(out) >= 0;
    free(r);
    if (!ok && n > 0) out[0] = 0;
    return ok;
}

/* 열린 포워딩 목록의 i 번째 — 없으면 0 */
int pb_entry(PbGw *g, int i, PbEntry *e) {
    char args[120], b[32];
    int st = 0;
    snprintf(args, sizeof args, "<NewPortMappingIndex>%d</NewPortMappingIndex>", i);
    char *r = soap(g->ctl, g->svc, "GetGenericPortMappingEntry", args, &st);
    memset(e, 0, sizeof *e);
    int ok = st == 200 && r && xget(r, "NewExternalPort", b, sizeof b);
    if (ok) {
        e->ext = atoi(b);
        xget(r, "NewProtocol", e->proto, sizeof e->proto);
        xget(r, "NewInternalPort", b, sizeof b);
        e->in = atoi(b);
        xget(r, "NewInternalClient", e->client, sizeof e->client);
        xget(r, "NewEnabled", b, sizeof b);
        e->enabled = atoi(b);
        xget(r, "NewPortMappingDescription", e->desc, sizeof e->desc);
        xget(r, "NewLeaseDuration", b, sizeof b);
        e->lease = atoi(b);
    }
    free(r);
    return ok;
}

/* 공개 STUN 으로 바깥에서 보이는 내 IPv4 (RFC 5389 Binding) — list = "호스트:포트,…" ("stun:" 앞머리 괜찮음) · 시험:
 * JDH_PORT_STUN */
int pb_stun(const char *list, char *out, int n) {
    wsInit();
    if (n > 0) out[0] = 0;
    const char *ev = getenv("JDH_PORT_STUN");
    if (ev && *ev) list = ev;
    char l[512];
    snprintf(l, sizeof l, "%s", list ? list : "");
    for (char *q = l, *e; *q; q = e) {
        e = strchr(q, ',');
        if (e) *e++ = 0;
        else e = q + strlen(q);
        if (!strncmp(q, "stun:", 5)) q += 5;
        char *co = strrchr(q, ':');
        if (!co) continue;
        *co = 0;
        struct addrinfo hints, *ai = NULL;
        memset(&hints, 0, sizeof hints);
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        if (getaddrinfo(q, co + 1, &hints, &ai) || !ai) continue;
        sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
        if (s == BADS) {
            freeaddrinfo(ai);
            continue;
        }
        stimeout(s, 1200);
        unsigned char req[20] = {0, 1, 0, 0, 0x21, 0x12, 0xA4, 0x42};
        for (int i = 8; i < 20; i++) req[i] = (unsigned char)(rand() & 255);
        int got = 0;
        for (int t = 0; t < 2 && !got; t++) {
            sendto(s, (const char *)req, 20, 0, ai->ai_addr, (int)ai->ai_addrlen);
            unsigned char r[600];
            int k = (int)recv(s, (char *)r, sizeof r, 0);
            if (k < 20 || r[0] != 1 || r[1] != 1 || memcmp(r + 4, req + 4, 16)) continue;
            int L = r[2] << 8 | r[3];
            if (L + 20 > k) L = k - 20;
            for (int p = 20; p + 4 <= 20 + L;) {
                int ty = r[p] << 8 | r[p + 1], al = r[p + 2] << 8 | r[p + 3];
                const unsigned char *v = r + p + 4;
                if (p + 4 + al > 20 + L) break;
                if ((ty == 0x0020 || ty == 0x0001) && al >= 8 && v[1] == 1) {
                    unsigned char a[4];
                    for (int i = 0; i < 4; i++) a[i] = ty == 0x0020 ? (unsigned char)(v[4 + i] ^ req[4 + i]) : v[4 + i];
                    snprintf(out, (size_t)n, "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
                    got = 1;
                    if (ty == 0x0020) break;
                }
                p += 4 + ((al + 3) & ~3);
            }
        }
        CLOSES(s);
        freeaddrinfo(ai);
        if (got) return 1;
    }
    return 0;
}

/* ---- Locmitt (방 하나 · TCP · 같은 포트) ---- */
static PbGw LMG;
static int MAPPED_PORT;

static int pubIp(unsigned a) {
    char b[20];
    snprintf(b, sizeof b, "%u.%u.%u.%u", a >> 24, (a >> 16) & 255, (a >> 8) & 255, a & 255);
    return pb_ip_kind(b) == 0;
}

/* 공유기에 port 를 엶 (lan = 이 PC 의 같은 네트워크 주소) → 바깥 주소 (호스트 순서 · 0 = 실패) · why = 실패 까닭 (짧게) */
unsigned upnp_map(int port, const char *lan, char *why, int wn) {
    if (!pb_find(&LMG, why, wn)) return 0;
    if (!pb_add(&LMG, "TCP", port, lan, "Locmitt", 7200, NULL, why, wn)) return 0;
    MAPPED_PORT = port;
    char ip[64];
    unsigned a = 0, b0, b1, b2, b3;
    if (pb_extip(&LMG, ip, sizeof ip) && sscanf(ip, "%u.%u.%u.%u", &b0, &b1, &b2, &b3) == 4)
        a = b0 << 24 | b1 << 16 | b2 << 8 | b3;
    if (!a || !pubIp(a)) {
        snprintf(why, (size_t)wn, "공유기의 바깥 주소가 사설 주소임 (공유기 뒤에 또 공유기 · 통신사 NAT)");
        return 0;
    }
    return a;
}

void upnp_unmap(void) {
    if (!MAPPED_PORT || !LMG.ctl[0]) return;
    pb_del(&LMG, "TCP", MAPPED_PORT);
    MAPPED_PORT = 0;
}
#endif
