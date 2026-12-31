/* l2_address.c — 주소 · 연결 정보 줄이기 · 짧은 코드
 * locmitt.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static unsigned ipParse0(const char *s);

static int ipPrivate(unsigned a) { return (a >> 16) == 0xc0a8 || (a >> 20) == 0xac1 || (a >> 24) == 10; }
#ifndef JB_WASM
/* 이 PC 의 사설 IPv4 (같은 네트워크 · 공유기 · 와이파이) — 먼저 바깥 길로 고른 주소 (peer.c) · 사설이 아니면 기기의
 * 주소들 중에서 (192.168 → 10 → 172.16) */
static unsigned lanPrivate(char *ip, int n) {
    peer_lan_addr(ip, n);
    unsigned a = ipParse0(ip);
    if (a && ipPrivate(a)) return a;
    unsigned best = 0;
    int rank = 9;
#define CONSIDER(x) \
    do { \
        unsigned v_ = (x); \
        int r_ = (v_ >> 16) == 0xc0a8 ? 0 : (v_ >> 24) == 10 ? 1 : (v_ >> 20) == 0xac1 ? 2 : 9; \
        if (r_ < rank) { \
            rank = r_; \
            best = v_; \
        } \
    } while (0)
#ifdef _WIN32
    char hn[256];
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    if (gethostname(hn, sizeof hn) == 0 && getaddrinfo(hn, NULL, &hints, &res) == 0) {
        for (struct addrinfo *p = res; p; p = p->ai_next)
            CONSIDER(ntohl(((struct sockaddr_in *)p->ai_addr)->sin_addr.s_addr));
        freeaddrinfo(res);
    }
#else
    struct ifaddrs *ifs = NULL;
    if (getifaddrs(&ifs) == 0) {
        for (struct ifaddrs *p = ifs; p; p = p->ifa_next)
            if (p->ifa_addr && p->ifa_addr->sa_family == AF_INET)
                CONSIDER(ntohl(((struct sockaddr_in *)p->ifa_addr)->sin_addr.s_addr));
        freeifaddrs(ifs);
    }
#endif
#undef CONSIDER
    if (best) snprintf(ip, n, "%u.%u.%u.%u", best >> 24, (best >> 16) & 255, (best >> 8) & 255, best & 255);
    return best;
}
#endif
static unsigned ipParse0(const char *s) {
    unsigned a, b, c, d;
    if (sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return 0;
    return (a << 24) | (b << 16) | (c << 8) | d;
}

static unsigned ipParse(const char *s) {
    unsigned a, b, c, d;
    if (sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return 0;
    return (a << 24) | (b << 16) | (c << 8) | d;
}

static void gameHash(void) { /* 같은 게임인지 — 프로젝트 이름의 FNV-1a */
    uint32_t h = 2166136261u;
    for (const char *p = P.name ? P.name : ""; *p; p++) {
        h ^= (unsigned char)*p;
        h *= 16777619u;
    }
    snprintf(GAME, sizeof GAME, "%08x", h);
}

static void randBytes(unsigned char *b, int n);

static unsigned rnd12(void) {
    unsigned char b[2];
    randBytes(b, 2);
    return (b[0] << 8 | b[1]) & 4095;
}

/* ---- 명령 ---- */
#define LRT(n, ...) \
    do { \
        pthread_mutex_unlock(&LMU); \
        RT(n, __VA_ARGS__); \
    } while (0)

static int sleepT(Env *env, Node *c) {
    extern int rt_peer_sleep(double ms, Env *env, Node *c);
    pthread_mutex_unlock(&LMU);
    int r = rt_peer_sleep(8, env, c);
    pthread_mutex_lock(&LMU);
    return r;
}

/* ---- 코드: 내 SDP 의 꼭 필요한 것만 (ICE 이름 · 비밀번호 · DTLS 지문 · 후보) 묶어 base64url — 받는 쪽이 같은 꼴의
 *   SDP 로 다시 만듦 (EXE · 브라우저 같은 C 코드)
 *   "LM" + base64url( 종류 (1 먼저 · 2 답) · 자리 · 게임 4 · PIN 2 · ufrag (길이 · 글자) · pwd · 지문 32 · 후보 수 ·
 *     (종류 · 주소 4/16 · 포트 2)… )
 *   후보 종류: 아래 2비트 = host · srflx (STUN 이 알려 준 바깥 주소) · 다음 2비트 = IPv4 · IPv6 · mDNS (브라우저가
 *     숨긴 이름 xxxxxxxx-….local) */
static const char B64U[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

static char *b64u(const unsigned char *b, int n) {
    char *o = malloc((size_t)n * 4 / 3 + 8), *w = o;
    for (int i = 0; i < n; i += 3) {
        unsigned v = (unsigned)b[i] << 16 | (i + 1 < n ? (unsigned)b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
        *w++ = B64U[v >> 18 & 63];
        *w++ = B64U[v >> 12 & 63];
        if (i + 1 < n) *w++ = B64U[v >> 6 & 63];
        if (i + 2 < n) *w++ = B64U[v & 63];
    }
    *w = 0;
    return o;
}

static int unb64u(const char *s, unsigned char *out, int cap) {
    unsigned v = 0;
    int bits = 0, n = 0;
    for (; *s; s++) {
        const char *q = strchr(B64U, *s);
        if (*s == '=' || *s == ' ' || *s == '\n' || *s == '\r' || *s == '\t') continue;
        if (!q) return -1;
        v = v << 6 | (unsigned)(q - B64U);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (n >= cap) return -1;
            out[n++] = (unsigned char)(v >> bits);
        }
    }
    return n;
}

static int hexv(int c) {
    return c >= '0' && c <= '9'   ? c - '0'
           : c >= 'a' && c <= 'f' ? c - 'a' + 10
           : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                  : -1;
}

static const char *sdpAttr(const char *sdp, const char *key, int *len) { /* "a=key:" 의 값 (줄 끝까지) */
    size_t kl = strlen(key);
    for (const char *p = sdp; p && *p;) {
        if (!strncmp(p, "a=", 2) && !strncmp(p + 2, key, kl) && p[2 + kl] == ':') {
            const char *v = p + 3 + kl;
            *len = (int)strcspn(v, "\r\n");
            return v;
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
    return NULL;
}

static int ip6Parse(const char *s,
                    unsigned char o[16]) { /* "2001:db8::1" → 16바이트 (IPv4 꼬리 · 범위 (%) 는 받지 않음) */
    unsigned short w[8];
    int n = 0, gap = -1;
    const char *p = s;
    if (p[0] == ':' && p[1] == ':') {
        gap = 0;
        p += 2;
    }
    while (*p && n < 8) {
        unsigned v = 0;
        int d = 0;
        while (hexv(*p) >= 0 && d < 4) {
            v = v << 4 | (unsigned)hexv(*p);
            p++;
            d++;
        }
        if (!d) return 0;
        w[n++] = (unsigned short)v;
        if (*p == ':' && p[1] == ':') {
            if (gap >= 0) return 0;
            gap = n;
            p += 2;
        } else if (*p == ':') {
            p++;
            if (!*p) return 0;
        } else if (*p) return 0;
    }
    if (*p || (gap < 0 && n != 8) || (gap >= 0 && n > 7)) return 0;
    unsigned short f[8] = {0};
    int z = gap < 0 ? 0 : 8 - n;
    for (int i = 0, k = 0; i < 8; i++) {
        if (gap >= 0 && i == gap) {
            i += z - 1;
            continue;
        }
        f[i] = w[k++];
    }
    for (int i = 0; i < 8; i++) {
        o[i * 2] = (unsigned char)(f[i] >> 8);
        o[i * 2 + 1] = (unsigned char)f[i];
    }
    return 1;
}

static char *sdpPack(const char *sdp, int kind, int slot) {
    unsigned char b[512];
    int n = 0, L;
    b[n++] = (unsigned char)kind;
    b[n++] = (unsigned char)slot;
    uint32_t g = (uint32_t)strtoul(GAME, NULL, 16);
    b[n++] = g >> 24;
    b[n++] = g >> 16;
    b[n++] = g >> 8;
    b[n++] = g;
    b[n++] = PIN >> 8;
    b[n++] = PIN & 255;
    const char *u = sdpAttr(sdp, "ice-ufrag", &L);
    if (!u || L < 1 || L > 255) return NULL;
    b[n++] = (unsigned char)L;
    memcpy(b + n, u, L);
    n += L;
    const char *pw = sdpAttr(sdp, "ice-pwd", &L);
    if (!pw || L < 1 || L > 255) return NULL;
    b[n++] = (unsigned char)L;
    memcpy(b + n, pw, L);
    n += L;
    const char *fp = sdpAttr(sdp, "fingerprint", &L);
    if (!fp || strncmp(fp, "sha-256 ", 8)) return NULL;
    {
        const char *h = fp + 8;
        for (int i = 0; i < 32; i++) {
            int a = hexv(h[0]), c = a >= 0 ? hexv(h[1]) : -1;
            if (a < 0 || c < 0) return NULL;
            b[n++] = (unsigned char)(a << 4 | c);
            h += 2;
            if (*h == ':') h++;
        }
    }
    int ci = n++, nc = 0;
    /* a=candidate:기초 1 udp 우선 주소 포트 typ 종류 … (부품 1 · udp · host / srflx 만 · IPv4 · IPv6 (휴대폰 통신망은
     * IPv6 끼리면 NAT 없이 바로) · mDNS) */
    for (const char *p = sdp; p && *p && nc < 10;) {
        if (!strncmp(p, "a=candidate:", 12)) {
            char fd[64], tr[16], ad[80], ty[16];
            unsigned comp, prio, port;
            if (sscanf(p + 12, "%63s %u %15s %u %79s %u typ %15s", fd, &comp, tr, &prio, ad, &port, ty) == 7 &&
                comp == 1 && (!strcmp(tr, "udp") || !strcmp(tr, "UDP")) && port < 65536) {
                int t = !strcmp(ty, "host") ? 0 : !strcmp(ty, "srflx") ? 1 : -1;
                unsigned char ab[16];
                int at = -1;
                unsigned a1, a2, a3, a4;
                if (t >= 0 && sscanf(ad, "%u.%u.%u.%u", &a1, &a2, &a3, &a4) == 4 && !strchr(ad, ':') &&
                    strlen(ad) <= 15) {
                    at = 0;
                    ab[0] = a1;
                    ab[1] = a2;
                    ab[2] = a3;
                    ab[3] = a4;
                }
                /* IPv6 (fe80 링크 로컬은 뺌) */
                else if (t >= 0 && strchr(ad, ':') && ip6Parse(ad, ab) && !(ab[0] == 0xfe && (ab[1] & 0xc0) == 0x80))
                    at = 1;
                else if (t >= 0 && strlen(ad) == 42 && !strcmp(ad + 36, ".local")) { /* mDNS: 8-4-4-4-12 hex */
                    int k = 0, ok = 1;
                    for (int i = 0; i < 36 && ok; i++) {
                        if (i == 8 || i == 13 || i == 18 || i == 23) {
                            ok = ad[i] == '-';
                            continue;
                        }
                        int h1 = hexv(ad[i]), h2 = hexv(ad[i + 1]);
                        if (h1 < 0 || h2 < 0) ok = 0;
                        else {
                            ab[k++] = (unsigned char)(h1 << 4 | h2);
                            i++;
                        }
                    }
                    if (ok && k == 16) at = 2;
                }
                if (at >= 0 && n + 19 < (int)sizeof b) {
                    b[n++] = (unsigned char)(t | at << 2);
                    memcpy(b + n, ab, at ? 16 : 4);
                    n += at ? 16 : 4;
                    b[n++] = port >> 8;
                    b[n++] = port & 255;
                    nc++;
                }
            }
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
    b[ci] = (unsigned char)nc;
    char *e = b64u(b, n), *o = fmtS("LM%s", e);
    free(e);
    return o;
}

static char *sdpUnpack(const char *code, int *kind, int *slot, uint32_t *game, unsigned *pin) {
    while (*code == ' ' || *code == '\n' || *code == '\r' || *code == '\t') code++;
    if (code[0] != 'L' || code[1] != 'M') return NULL;
    unsigned char b[512];
    int n = unb64u(code + 2, b, sizeof b), i = 0;
    if (n < 8 + 2 + 32 + 1) return NULL;
    *kind = b[i++];
    *slot = b[i++];
    *game = (uint32_t)b[i] << 24 | (uint32_t)b[i + 1] << 16 | (uint32_t)b[i + 2] << 8 | b[i + 3];
    i += 4;
    *pin = (unsigned)b[i] << 8 | b[i + 1];
    i += 2;
    char uf[256], pw[256], fp[100];
    int L = b[i++];
    if (i + L > n) return NULL;
    memcpy(uf, b + i, L);
    uf[L] = 0;
    i += L;
    L = b[i++];
    if (i + L > n) return NULL;
    memcpy(pw, b + i, L);
    pw[L] = 0;
    i += L;
    /* 줄 바꿈으로 다른 줄을 끼워 넣지 못하게 */
    for (const char *q = uf; *q; q++)
        if (!isalnum((unsigned char)*q) && !strchr("+/-_=", *q)) return NULL;
    for (const char *q = pw; *q; q++)
        if (!isalnum((unsigned char)*q) && !strchr("+/-_=", *q)) return NULL;
    if (i + 33 > n) return NULL;
    {
        char *w = fp;
        for (int k = 0; k < 32; k++) w += sprintf(w, "%s%02X", k ? ":" : "", b[i + k]);
    }
    i += 32;
    int nc = b[i++];
    char *sdp = fmtS(
        "v=0\r\no=- %u 2 IN IP4 127.0.0.1\r\ns=-\r\nt=0 0\r\na=group:BUNDLE 0\r\na=msid-semantic: WMS\r\nm=application 9 "
        "UDP/DTLS/SCTP webrtc-datachannel\r\nc=IN IP4 0.0.0.0\r\n"
        "a=ice-ufrag:%s\r\na=ice-pwd:%s\r\na=ice-options:trickle\r\na=fingerprint:sha-256 "
        "%s\r\na=setup:%s\r\na=mid:0\r\na=sctp-port:5000\r\na=max-message-size:262144\r\n",
        (unsigned)(peer_ms() & 0x7fffffff), uf, pw, fp, *kind == 1 ? "actpass" : "active");
    for (int k = 0; k < nc; k++) {
        if (i + 1 > n) {
            free(sdp);
            return NULL;
        }
        int f = b[i++], t = f & 3, at = f >> 2 & 3, al = at ? 16 : 4;
        if (i + al + 2 > n) {
            free(sdp);
            return NULL;
        }
        char ad[64];
        if (at == 0) snprintf(ad, sizeof ad, "%u.%u.%u.%u", b[i], b[i + 1], b[i + 2], b[i + 3]);
        else if (at == 2) {
            char *w = ad;
            for (int q = 0; q < 16; q++) {
                if (q == 4 || q == 6 || q == 8 || q == 10) *w++ = '-';
                w += sprintf(w, "%02x", b[i + q]);
            }
            strcpy(w, ".local");
        } else {
            char *w = ad;
            for (int q = 0; q < 16; q += 2) w += sprintf(w, "%s%x", q ? ":" : "", b[i + q] << 8 | b[i + q + 1]);
        }
        i += al;
        unsigned port = (unsigned)b[i] << 8 | b[i + 1];
        i += 2;
        char *c2 = fmtS("%sa=candidate:%d 1 udp %u %s %u typ %s%s\r\n", sdp, k + 1, t ? 1686052607u : 2122260223u, ad,
                        port, t ? "srflx raddr 0.0.0.0 rport 0" : "host", "");
        free(sdp);
        sdp = c2;
    }
    char *c3 = fmtS("%sa=end-of-candidates\r\n", sdp);
    free(sdp);
    return c3;
}

/* 내 SDP 가 다 모이기를 기다림 (후보 모으기 · 3초 넘으면 모인 만큼) — 잠금을 풀고 기다림 */
static char *rtcLocal(int id, Env *env, Node *c, int *st) {
    double t0 = perf_now();
    char buf[8192];
    for (;;) {
        int r = lm_rtc_local(id, buf, sizeof buf);
        if (r > 0) {
            buf[r < (int)sizeof buf ? r : (int)sizeof buf - 1] = 0;
            return strdup(buf);
        }
        if (r == -2 || perf_now() - t0 > 6000) return NULL;
        int k = sleepT(env, c);
        if (k != S_OK) {
            *st = k;
            return NULL;
        }
    }
}

/* ---- 짧은 코드 (공개 MQTT 중계 · 0.9.1 · 사용자가 고름) ----
 *   방장 lm.offer() → 코드 10자 (Crockford base32 · 50비트 · 「XXXX-XXXX-XX」) · 참가자 lm.answer("코드") → 답신 6자
 *     (「XXX-XXX」 · 주제의 끝) → 방장 lm.accept · 한 코드로 여러 명
 *   공개 MQTT 중계 (wss · 여러 곳에 동시에) 로 WebRTC 연결 정보 (sdpPack) 만 주고받음 → 이어진 뒤 데이터는 바로 (P2P)
 *     · 중계에는 남지 않음
 *   주제 = "locmitt1/" + sha256("locmitt-topic:" + 코드) 앞 12바이트 · 방장 = 주제/h · 참가자 = 주제/g/<무작위>
 *   내용은 코드에서 만든 열쇠로 감춤 · 위조 막기 (sha256 흐름 암호 + HMAC-SHA256 16바이트) — 코드를 모르면 읽거나
 *     끼어들 수 없음
 *   {"t":"o","g":참가자,"s":"LM…"} (참가자 → 방장 · 답이 올 때까지 3초마다) · {"t":"a","s":"LM…"} ·
 *     {"t":"d","why":"game|full"} (방장 → 참가자)
 *   중계: JDH_LOCMITT_RELAY (쉼표로 · 시험) · 없으면 아래 공개 중계 셋 — 그 서버들이 멈추면 코드는 안 됨 (일련번호는
 *     그대로) */
void jb_sha256(const void *m, size_t n, unsigned char out[32]);
char *jb_rand_token(int n);
int jdh_ws_open_proto(const char *url, const char *proto);
static const char *RELAYS_DEF =
    "wss://broker.emqx.io:8084/mqtt,wss://broker.hivemq.com:8884/mqtt,wss://test.mosquitto.org:8081/mqtt";
static const char C32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

/* st: 0 여는 중 · 1 CONNECT 보냄 · 2 구독함 · 3 끊김 */
typedef struct {
    int ws, st;
    unsigned char *buf;
    int bn;
    long long t0, ping;
} RL;

static RL RLS[4];
static int NRL;
static char TOPIC[64], SUBT[96];
static unsigned char KEY[32];
/* 참가자 */
static char GID[24];
static int GRTC, GANS;
static unsigned char *GOFFER;
static int GOFN;
static long long GSENT;

/* 방장: 중계로 들어오려는 참가자 (gid = 답신 코드 6자 · ok = 방장이 lm.accept 로 허락함) */
typedef struct {
    char gid[24];
    int rtc, ok;
    unsigned char *ans;
    int an;
    long long t0;
} HP;

static HP HPS[16];
static int NHP;

static void randBytes(unsigned char *b, int n) {
    char *h = jb_rand_token(n * 2);
    for (int i = 0; i < n; i++) {
        unsigned v = 0;
        sscanf(h + i * 2, "%2x", &v);
        b[i] = (unsigned char)v;
    }
    free(h);
}

static void codeMake(char *out) {
    unsigned char r[10];
    randBytes(r, 10);
    for (int i = 0; i < 10; i++) out[i] = C32[r[i] & 31];
    out[10] = 0;
}

static void codeShow(const char *c, char *o) { snprintf(o, 20, "%.4s-%.4s-%.2s", c, c + 4, c + 8); }

static int codeNorm(const char *in, char *out, int want) { /* 소문자 · - · 빈칸 · O→0 · I/L→1 · U→V 를 받아 줌 */
    int n = 0;
    for (const char *p = in; *p; p++) {
        char ch = *p;
        if (ch == '-' || ch == ' ' || ch == '\t') continue;
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        if (ch == 'O') ch = '0';
        if (ch == 'I' || ch == 'L') ch = '1';
        if (ch == 'U') ch = 'V';
        if (!strchr(C32, ch) || n >= want) return 0;
        out[n++] = ch;
    }
    out[n] = 0;
    return n == want;
}

static void codeDerive(const char *code) {
    char b[64];
    unsigned char h[32];
    snprintf(b, sizeof b, "locmitt-topic:%s", code);
    jb_sha256(b, strlen(b), h);
    int w = snprintf(TOPIC, sizeof TOPIC, "locmitt1/");
    for (int i = 0; i < 12; i++) w += snprintf(TOPIC + w, sizeof TOPIC - w, "%02x", h[i]);
    snprintf(b, sizeof b, "locmitt-key:%s", code);
    jb_sha256(b, strlen(b), KEY);
}

static void hmac16(const unsigned char *m, int n, unsigned char out[16]) {
    unsigned char k[64], ih[32], *t = malloc((size_t)n + 64);
    memset(k, 0, 64);
    memcpy(k, KEY, 32);
    for (int i = 0; i < 64; i++) t[i] = k[i] ^ 0x36;
    memcpy(t + 64, m, (size_t)n);
    jb_sha256(t, (size_t)n + 64, ih);
    unsigned char o[96];
    for (int i = 0; i < 64; i++) o[i] = k[i] ^ 0x5c;
    memcpy(o + 64, ih, 32);
    unsigned char f[32];
    jb_sha256(o, 96, f);
    memcpy(out, f, 16);
    free(t);
}

static void xorStream(const unsigned char *nonce, unsigned char *d, int n) {
    unsigned char blk[48], ks[32];
    memcpy(blk, KEY, 32);
    memcpy(blk + 32, nonce, 12);
    for (int i = 0; i < n; i += 32) {
        unsigned c = (unsigned)(i / 32);
        blk[44] = (unsigned char)(c >> 24);
        blk[45] = (unsigned char)(c >> 16);
        blk[46] = (unsigned char)(c >> 8);
        blk[47] = (unsigned char)c;
        jb_sha256(blk, 48, ks);
        for (int k = 0; k < 32 && i + k < n; k++) d[i + k] ^= ks[k];
    }
}

static unsigned char *seal(const char *plain, int *outn) { /* 12 nonce · 감춘 글자 · 16 HMAC */
    int n = (int)strlen(plain);
    unsigned char *o = malloc((size_t)n + 28);
    randBytes(o, 12);
    memcpy(o + 12, plain, (size_t)n);
    xorStream(o, o + 12, n);
    hmac16(o, n + 12, o + 12 + n);
    *outn = n + 28;
    return o;
}

static char *unseal(const unsigned char *b, int n) {
    if (n < 29 || n > 65536) return NULL;
    unsigned char t[16];
    hmac16(b, n - 16, t);
    int bad = 0;
    for (int i = 0; i < 16; i++) bad |= t[i] ^ b[n - 16 + i];
    if (bad) return NULL;
    char *o = malloc((size_t)n - 27);
    memcpy(o, b + 12, (size_t)n - 28);
    xorStream(b, (unsigned char *)o, n - 28);
    o[n - 28] = 0;
    return o;
}
