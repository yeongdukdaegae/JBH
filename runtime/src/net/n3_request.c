/* n3_request.c — 서버: WebSocket 틀 · 한도 · 요청 머리 검사 · 공개 폴더
 * net.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void b64(const unsigned char *s, int n, char *o) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int k = 0;
    for (int i = 0; i < n; i += 3) {
        unsigned v = (unsigned)s[i] << 16 | (i + 1 < n ? (unsigned)s[i + 1] << 8 : 0) | (i + 2 < n ? s[i + 2] : 0);
        o[k++] = T[v >> 18 & 63];
        o[k++] = T[v >> 12 & 63];
        o[k++] = i + 1 < n ? T[v >> 6 & 63] : '=';
        o[k++] = i + 2 < n ? T[v & 63] : '=';
    }
    o[k] = 0;
}

static const char *reason(int st) {
    switch (st) {
        case 200: return "OK";
        case 201: return "Created";
        case 202: return "Accepted";
        case 204: return "No Content";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 411: return "Length Required";
        case 413: return "Payload Too Large";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 503: return "Service Unavailable";
        default: return st < 300 ? "OK" : st < 400 ? "Redirect" : st < 500 ? "Client Error" : "Server Error";
    }
}

/* 답 보내기: 사용자가 준 머리에서 Content-Length · Connection 은 빼고 엔진이 붙임
 *   cx = 엔진이 붙이는 CORS 머리 (corsHdr · 0.10.1) — 사용자가 Access-Control-Allow-Origin 을 직접 주면 cx 는 붙이지
 *     않음 · n = 본문 길이 (HEAD · 304 는 본문 없이 길이만) */
static void hdrPut(char **w,
                   const char *uh) { /* "이름: 값\n…" → CRLF 줄 (끼워 넣기 · 빈칸 이름 · 엔진이 붙이는 머리는 뺌) */
    for (const char *p = uh; *p;) {
        const char *e = strchr(p, '\n');
        size_t ln = e ? (size_t)(e - p) : strlen(p);
        while (ln && p[ln - 1] == '\r') ln--;
        int skip = !ln || !memchr(p, ':', ln) || (ln >= 15 && lowEq(p, "content-length:", 15)) ||
                   (ln >= 11 && lowEq(p, "connection:", 11)) || (ln >= 18 && lowEq(p, "transfer-encoding:", 18)) ||
                   (ln >= 5 && lowEq(p, "host:", 5));
        /* CR · LF · NUL 등 = 머리 끼워 넣기 */
        for (size_t i = 0; i < ln && !skip; i++) {
            unsigned char ch = (unsigned char)p[i];
            if ((ch < 32 && ch != '\t') || ch == 127) skip = 1;
        }
        /* 이름에 빈칸 없음 */
        if (!skip) {
            const char *co = memchr(p, ':', ln);
            if (co == p) skip = 1;
            for (const char *q = p; q < co && !skip; q++)
                if (*q == ' ' || *q == '\t') skip = 1;
        }
        if (!skip) {
            memcpy(*w, p, ln);
            *w += ln;
            *(*w)++ = '\r';
            *(*w)++ = '\n';
        }
        p = e ? e + 1 : p + strlen(p);
    }
}

static int srvHead(Io *io, int st, const char *uh, const char *cx, long long n) {
    uh = uh ? uh : "";
    cx = cx ? cx : "";
    char tmp[8];
    if (hdrGet(uh, "access-control-allow-origin", tmp, sizeof tmp)) cx = "";
    char *h = malloc((strlen(uh) + strlen(cx)) * 2 + 256), *w = h;
    w += sprintf(w, "HTTP/1.1 %d %s\r\nContent-Length: %lld\r\nConnection: close\r\n", st, reason(st), n);
    if (!hdrGet(uh, "content-type", tmp, sizeof tmp)) w += sprintf(w, "Content-Type: text/plain; charset=utf-8\r\n");
    hdrPut(&w, cx);
    hdrPut(&w, uh);
    *w++ = '\r';
    *w++ = '\n';
    int ok = ioSend(io, h, (size_t)(w - h));
    free(h);
    return ok;
}

static void srvReply(Io *io, int st, const char *uh, const char *cx, const unsigned char *body, int n) {
    if (srvHead(io, st, uh, cx, n) && n) ioSend(io, body, (size_t)n);
}

static void srvBye(Io *io, int st, const char *msg) {
    srvReply(io, st, NULL, NULL, (const unsigned char *)msg, (int)strlen(msg));
    ioClose(io);
}

/* 서버 쪽 WebSocket 틀 (가리지 않음) — 머리 + 내용을 한 덩어리로 */
static unsigned char *frameMake(int op, const void *d, int n, int *outn) {
    unsigned char h[10];
    int k = 0;
    h[k++] = (unsigned char)(0x80 | op);
    if (n < 126) h[k++] = (unsigned char)n;
    else if (n < 65536) {
        h[k++] = 126;
        h[k++] = (unsigned char)(n >> 8);
        h[k++] = (unsigned char)n;
    } else {
        h[k++] = 127;
        for (int i = 7; i >= 0; i--) h[k++] = (unsigned char)(((unsigned long long)n >> (8 * i)) & 255);
    }
    unsigned char *b = malloc((size_t)k + (size_t)n + 1);
    if (!b) return NULL;
    memcpy(b, h, (size_t)k);
    if (n) memcpy(b + k, d, (size_t)n);
    *outn = k + n;
    return b;
}

static pthread_cond_t WCV = PTHREAD_COND_INITIALIZER; /* 쓰기 스레드를 깨움 */

/* MU 를 잡은 채로 — 큐에 넣기만 (보내기는 쓰기 스레드) · 큐가 16MB 를 넘거나 쓰기가 끝났으면 0 */
static int outPush(Conn *c, int op, const void *d, int n, int shut) {
    if (c->wdead || c->wexit || c->obytes + n > NET_CAP) return 0;
    int fn = 0;
    unsigned char *b = frameMake(op, d, n, &fn);
    Msg *m = b ? malloc(sizeof *m) : NULL;
    if (!m) {
        free(b);
        return 0;
    }
    m->b = b;
    m->n = fn;
    m->shut = shut;
    m->next = NULL;
    if (c->ot) c->ot->next = m;
    else c->oh = m;
    c->ot = m;
    c->obytes += fn;
    pthread_cond_broadcast(&WCV);
    return 1;
}

typedef struct {
    Conn *c;
    Io *io;
} WArg;

static void *wsWriter(void *a) {
    Conn *c = ((WArg *)a)->c;
    Io *io = ((WArg *)a)->io;
    pthread_mutex_lock(&MU);
    for (;;) {
        while (!c->oh && !c->wexit) pthread_cond_wait(&WCV, &MU);
        Msg *m = c->oh;
        if (!m) break;
        c->oh = m->next;
        if (!c->oh) c->ot = NULL;
        c->obytes -= m->n;
        pthread_mutex_unlock(&MU);
        /* 받지 않는 클라이언트면 SO_SNDTIMEO 에서 실패 */
        int ok = ioSend(io, m->b, (size_t)m->n), sh = m->shut;
        free(m->b);
        free(m);
        pthread_mutex_lock(&MU);
        /* 읽기 쪽도 깨어나 끝남 */
        if (!ok || sh) {
            c->wdead = 1;
            msgFree(c->oh);
            c->oh = c->ot = NULL;
            c->obytes = 0;
            shutdown(io->s, 2);
            break;
        }
    }
    pthread_mutex_unlock(&MU);
    return NULL;
}

/* 틀 하나의 나머지를 받음 · 실패 = 끊김 또는 시간 초과 */
static int wsRead(Io *io, void *b, size_t n) { return ioRecvN(io, b, n); }

/* limBytes: 메시지 최대 · limRate: 초당 틀 수 (0 = 제한 없음) */
static void srvWsLoop(Conn *c, Io *io, int limBytes, int limRate) {
    unsigned char *acc = NULL;
    int an = 0, cap = 0, pinged = 0, inMsg = 0, nsec = 0;
    time_t sec = 0;
    for (;;) {
        unsigned char h[2];
        int k = ioRecv(io, h, 1);
        if (k <= 0) { /* 조용함: 한 번은 ping 을 보내 보고, 그래도 조용하면 닫음 (WS_IDLE 두 번) */
            if (k < 0 && skTimedOut() && !pinged) {
                pthread_mutex_lock(&MU);
                int ok = outPush(c, 9, "jb", 2, 0);
                pthread_mutex_unlock(&MU);
                if (!ok) break;
                pinged = 1;
                continue;
            }
            break;
        }
        pinged = 0;
        if (limRate > 0) { /* 초당 틀 수를 넘으면 1008 (정책 위반) 으로 닫음 */
            time_t now = time(NULL);
            if (now != sec) {
                sec = now;
                nsec = 0;
            }
            if (++nsec > limRate) {
                pthread_mutex_lock(&MU);
                outPush(c, 8, "\x03\xf0", 2, 1);
                pthread_mutex_unlock(&MU);
                break;
            }
        }
        if (!wsRead(io, h + 1, 1)) break;
        int op = h[0] & 15, fin = h[0] & 0x80, masked = h[1] & 0x80;
        unsigned long long len = h[1] & 127;
        if (h[0] & 0x70) break; /* RSV (확장 없음) */
        if ((op > 2 && op < 8) || op > 10) break; /* 없는 opcode */
        if (!masked) break; /* 클라이언트 틀은 반드시 가림 (RFC 6455) */
        if (op >= 8 && (!fin || len > 125)) break; /* 제어 틀은 조각 없이 125 바이트까지 */
        if (op == 0 && !inMsg) break; /* 이을 메시지가 없음 */
        if ((op == 1 || op == 2) && inMsg) break; /* 앞 메시지가 안 끝났는데 새 메시지 */
        if (len == 126) {
            unsigned char e[2];
            if (!wsRead(io, e, 2)) break;
            len = (unsigned long long)e[0] << 8 | e[1];
        } else if (len == 127) {
            unsigned char e[8];
            if (!wsRead(io, e, 8)) break;
            len = 0;
            for (int i = 0; i < 8; i++) len = len << 8 | e[i];
        }
        unsigned char mk[4];
        if (!wsRead(io, mk, 4)) break;
        /* 너무 큼: 1009 로 닫음 */
        if (len > (unsigned long long)limBytes ||
            (op < 8 && (unsigned long long)an + len > (unsigned long long)limBytes)) {
            pthread_mutex_lock(&MU);
            outPush(c, 8, "\x03\xf1", 2, 1);
            pthread_mutex_unlock(&MU);
            break;
        }
        unsigned char *p = malloc(len ? (size_t)len : 1);
        if (!p) break;
        if (len && !wsRead(io, p, (size_t)len)) {
            free(p);
            break;
        }
        for (unsigned long long i = 0; i < len; i++) p[i] ^= mk[i & 3];
        if (op == 8) {
            pthread_mutex_lock(&MU);
            outPush(c, 8, p, len >= 2 ? 2 : 0, 0);
            pthread_mutex_unlock(&MU);
            free(p);
            break;
        }
        if (op == 9) {
            pthread_mutex_lock(&MU);
            int ok = outPush(c, 10, p, (int)len, 0);
            pthread_mutex_unlock(&MU);
            free(p);
            if (!ok) break;
            continue;
        }
        if (op == 10) { /* pong — 우리가 보낸 핑 (8 바이트 = 보낸 시각) 이면 걸린 시간 */
            if (len == 8) {
                long long ts = 0;
                for (int i = 0; i < 8; i++) ts = ts << 8 | p[i];
                long long d = msNow() - ts;
                pthread_mutex_lock(&MU);
                if (d >= 0 && d < 600000) c->rtt = (int)d;
                pthread_mutex_unlock(&MU);
            }
            free(p);
            continue;
        }
        int okg = grow(&acc, &an, &cap, p, (int)len);
        free(p);
        if (!okg) break;
        inMsg = !fin;
        if (fin) {
            wsPush(c, acc ? acc : calloc(1, 1), an);
            acc = NULL;
            an = 0;
            cap = 0;
        }
    }
    free(acc);
}

/* 받은 접속 스레드 수 (머리 · 본문을 받는 중 포함) · 받는 중 · 답을 기다리는 본문의 합 — MU */
static int ACTIVE;
static long long REQMEM;

/* jdh_srv_limit 의 초당 횟수: 서버 · 보낸 곳 (IP) 마다 이번 초에 받은 접속 수 — MU · 칸이 모자라면 가장 오래된 것을 씀 */
typedef struct {
    int sid;
    unsigned ip;
    time_t sec;
    int n;
} Rate;

static Rate RT[1024];

static int rateHit(int sid, unsigned ip, int lim) { /* 1 = 넘음 */
    time_t now = time(NULL);
    unsigned h = (ip * 2654435761u) ^ (unsigned)sid;
    Rate *best = NULL;
    for (int i = 0; i < 8; i++) {
        Rate *r = &RT[(h + (unsigned)i) % 1024];
        if (r->sid == sid && r->ip == ip) {
            if (r->sec != now) {
                r->sec = now;
                r->n = 0;
            }
            return ++r->n > lim;
        }
        if (!best || r->sec < best->sec) best = r;
    }
    best->sid = sid;
    best->ip = ip;
    best->sec = now;
    best->n = 1;
    return 1 > lim;
}

/* MU */
static int srvLimBytes(int sid) {
    Conn *sv = slotOf(sid, K_SRV);
    return sv && sv->limBytes > 0 ? sv->limBytes : NET_CAP;
}

static int srvLimRate(int sid) {
    Conn *sv = slotOf(sid, K_SRV);
    return sv ? sv->limRate : 0;
} /* MU */

/* 아직 요청을 다 보내지 않은 접속이 어디서 왔는지 — 한 주소가 말없는 접속으로 자리 (NET_PEND) 를 다 차지하지 못하게
 * (MU · 0 = 빈 칸) */
#define NET_PENDIP 64
static unsigned PENDIP[NET_PEND];

static int pendAdd(unsigned ip) { /* 칸 번호 · -1 = 이 주소에서 너무 많음 */
    int n = 0, at = -1;
    if (!ip) ip = 1;
    for (int i = 0; i < NET_PEND; i++)
        if (PENDIP[i] == ip) n++;
        else if (!PENDIP[i]) at = i;
    if (n >= NET_PENDIP || at < 0) return -1;
    PENDIP[at] = ip;
    return at;
}

static void pendDone(int *at) {
    if (*at < 0) return;
    pthread_mutex_lock(&MU);
    PENDIP[*at] = 0;
    pthread_mutex_unlock(&MU);
    *at = -1;
}

typedef struct {
    sk_t s;
    int sid;
    char addr[64];
    TCred *cr;
    int pend;
} Acc;

/* 남은 시간 (마감까지) 을 받기 시간 제한으로 — 0 이하면 마감 지남 */
static int dlLeft(sk_t s, time_t dl) {
    long left = (long)(dl - time(NULL));
    if (left <= 0) return 0;
    skTimeout(s, (int)(left * 1000));
    return 1;
}

static int tokenCh(char ch) { return ch > 32 && ch < 127 && !strchr("()<>@,;:\\\"/[]?={}", ch); }

/* 요청 머리 검사 (보안 점검 6): 줄마다 "이름: 값" · 이름은 토큰 (빈칸 없음) · 값에 제어 문자 없음 · 이어 쓰기
 * (obs-fold) 없음 */
static int hdrValid(const char *hd) {
    for (const char *p = hd; *p;) {
        const char *e = strchr(p, '\n');
        size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln) {
            const char *co = memchr(p, ':', ln);
            if (!co || co == p) return 0;
            for (const char *q = p; q < co; q++)
                if (!tokenCh(*q)) return 0;
            for (const char *q = co + 1; q < p + ln; q++) {
                unsigned char ch = (unsigned char)*q;
                if ((ch < 32 && ch != '\t') || ch == 127) return 0;
            }
        }
        p = e ? e + 1 : p + ln;
    }
    return 1;
}

/* Content-Length: 숫자만 · 여러 번이면 모두 같아야 · -1 = 없음 · -2 = 틀림 */
static long long hdrLength(const char *hd) {
    long long v = -1;
    for (const char *p = hd; *p;) {
        const char *e = strchr(p, '\n');
        size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln > 15 && lowEq(p, "content-length:", 15)) {
            const char *q = p + 15, *z = p + ln;
            while (q < z && (*q == ' ' || *q == '\t')) q++;
            while (z > q && (z[-1] == ' ' || z[-1] == '\t')) z--;
            if (q == z || z - q > 10) return -2;
            long long x = 0;
            for (const char *r = q; r < z; r++) {
                if (*r < '0' || *r > '9') return -2;
                x = x * 10 + (*r - '0');
            }
            if (v >= 0 && v != x) return -2;
            v = x;
        }
        p = e ? e + 1 : p + ln;
    }
    return v;
}

/* 속인 머리 막기: 한 번만 와야 하는 머리가 두 번 · Host 가 없거나 주소 모양이 아님 · 길이를 두 가지로 말함 → 거절
 * (앞의 프록시와 이 서버가 서로 다르게 읽는 틈을 없앰) */
static int hdrCount(const char *hd, const char *name) {
    size_t L = strlen(name);
    int n = 0;
    for (const char *p = hd; *p;) {
        const char *e = strchr(p, '\n');
        size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln > L && p[L] == ':' && lowEq(p, name, L)) n++;
        p = e ? e + 1 : p + ln;
    }
    return n;
}

static int hdrLies(const char *hd, int v11) { /* 1 = 거절 */
    static const char *ONE[] = {"host",
                                "transfer-encoding",
                                "origin",
                                "upgrade",
                                "sec-websocket-key",
                                "sec-websocket-version",
                                "authorization",
                                "content-type",
                                "content-encoding",
                                "if-none-match",
                                "range",
                                "user-agent",
                                "referer",
                                NULL};
    for (int i = 0; ONE[i]; i++)
        if (hdrCount(hd, ONE[i]) > 1) return 1;
    char h[300] = "";
    int has = hdrGet(hd, "host", h, sizeof h);
    if (!has && v11) return 1;
    if (has) {
        size_t L = strlen(h);
        if (L > 262) return 1; /* 이름 255 + :포트 */
        const char *co = h[0] == '[' ? strchr(h, ']') : strchr(h, ':');
        if (h[0] == '[') {
            if (!co) return 1;
            for (const char *q = h + 1; q < co; q++)
                if (!strchr("0123456789abcdefABCDEF:.", *q)) return 1;
            co++;
            if (!*co) co = NULL;
            else if (*co != ':') return 1;
        }
        for (const char *q = h[0] == '[' ? "" : h; *q && q != co; q++)
            if (!((unsigned char)*q >= 128 || (*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'z') ||
                  (*q >= 'A' && *q <= 'Z') || *q == '.' || *q == '-' || *q == '_'))
                return 1;
        if (co) {
            int pt = 0;
            for (const char *q = co + 1; *q; q++) {
                if (*q < '0' || *q > '9' || (pt = pt * 10 + *q - '0') > 65535) return 1;
            }
        }
    }
    long long len = hdrLength(hd);
    if (len == -2) return 1;
    return len >= 0 && hdrCount(hd, "transfer-encoding");
}

/* 「나는 이 주소에서 왔다」 고 말하는 머리 (X-Forwarded-For 등) 는 누구나 지어낼 수 있음 → 이 컴퓨터 · 같은
 * 네트워크의 프록시가 붙인 것만 남기고, 인터넷에서 바로 온 접속의 것은 코드에 넘기기 전에 뺌 */
static int addrInside(const char *a) {
    unsigned b[4];
    if (sscanf(a, "%u.%u.%u.%u", b, b + 1, b + 2, b + 3) != 4) return 0;
    return b[0] == 127 || b[0] == 10 || (b[0] == 172 && b[1] >= 16 && b[1] <= 31) || (b[0] == 192 && b[1] == 168) ||
           (b[0] == 169 && b[1] == 254) || (b[0] == 100 && b[1] >= 64 && b[1] <= 127);
}

static void hdrForged(char *hd) {
    static const char *F[] = {"forwarded:",        "x-forwarded",
                              "x-real-ip:",        "x-client-ip:",
                              "client-ip:",        "x-cluster-client-ip:",
                              "true-client-ip:",   "cf-connecting-ip",
                              "fastly-client-ip:", "x-original-url:",
                              "x-rewrite-url:",    "x-original-host:",
                              "x-host:",           NULL};
    char *w = hd;
    for (const char *p = hd; *p;) {
        const char *e = strchr(p, '\n');
        size_t ln = e ? (size_t)(e - p) + 1 : strlen(p);
        int cut = 0;
        for (int i = 0; F[i] && !cut; i++) {
            size_t L = strlen(F[i]);
            cut = ln >= L && lowEq(p, F[i], L);
        }
        if (!cut) {
            memmove(w, p, ln);
            w += ln;
        }
        p += ln;
    }
    *w = 0;
}

/* ================= 정적 파일 · CORS (zer.serve · zer.cors) =================
 *   정적 파일: GET · HEAD 이고 zer.serve 의 경로 아래에 그 파일이 있으면 접속 스레드가 바로 보냄 (JB 코드의 차례를
 *     기다리지 않음 · 밴 · 라우트와 상관없음)
 *     없으면 지금처럼 JB 코드로 (zer.route · receive) · 폴더면 끝에 / 를 붙여 301 · 폴더/ = 폴더/index.html
 *     디스크 (프로젝트 폴더로 실행: 고치면 바로 반영) 또는 메모리 (EXE 에 든 파일 · 등록할 때 넘겨받은 주소를 끝까지 씀)
 *     막는 것: .. · 점으로 시작하는 이름 (.env · .git) · \ : * ? " < > | · Windows 예약 이름 (CON · NUL …) · 끝이 점
 *       · 빈칸 · 폴더 밖을 가리키는 링크 (리눅스)
 *     ETag (크기 + 수정 시각 / 내용 해시) · If-None-Match → 304 · Cache-Control: no-cache (늘 다시 물음) · nosniff
 *   CORS: 엔진이 모든 답에 붙임 (정적 · JB 코드 · 오류) · OPTIONS (미리 묻기) 는 엔진이 바로 204
 *     기본 = "*" (예전과 같음 · HTML · APK 게임이 다른 주소에서 접속) · zer.cors("srv", "https://a.com
 *       https://b.com") = 그 주소만 (쿠키 허용) · "" = 끔 (같은 주소만)
 *   등록한 마운트는 지우지 않음 (접속 스레드가 잠금 없이 읽음 · 바꾸는 일은 드묾) */
typedef struct {
    char *rel;
    const unsigned char *b;
    size_t n;
    unsigned long long h;
} SvF;

typedef struct SvMount {
    char *pre, *disk;
    SvF *f;
    int nf;
    struct SvMount *next;
} SvMount;

static int originIn(const char *list, const char *o) { /* 빈칸 · 쉼표로 나눈 목록에 정확히 있는지 */
    size_t L = strlen(o);
    if (!L) return 0;
    for (const char *p = list; *p;) {
        while (*p == ' ' || *p == ',' || *p == '\t') p++;
        const char *e = p;
        while (*e && *e != ' ' && *e != ',' && *e != '\t') e++;
        if ((size_t)(e - p) == L && !strncmp(p, o, L)) return 1;
        p = e;
    }
    return 0;
}

/* MU 를 잡은 채로 · pre = 미리 묻기 (OPTIONS) */
static void corsHdr(const Conn *sv, const char *hd, int pre, char *o, size_t n) {
    o[0] = 0;
    if (!sv) return;
    const char *pol = sv->corsSet ? (sv->cors ? sv->cors : "") : "*";
    if (!*pol) return;
    int any = !strcmp(pol, "*");
    char org[300] = "";
    hdrGet(hd, "origin", org, sizeof org);
    size_t w = 0;
    if (any) w += (size_t)snprintf(o, n, "Access-Control-Allow-Origin: *\n");
    else {
        /* 목록에 없는 주소: 허용 머리 없음 → 브라우저가 막음 */
        if (!originIn(pol, org)) {
            snprintf(o, n, "Vary: Origin\n");
            return;
        }
        w += (size_t)snprintf(
            o, n, "Access-Control-Allow-Origin: %s\nAccess-Control-Allow-Credentials: true\nVary: Origin\n", org);
    }
    if (pre && w < n) {
        char rh[300] = "";
        hdrGet(hd, "access-control-request-headers", rh, sizeof rh);
        for (char *q = rh; *q; q++)
            if (!(tokenCh(*q) || *q == ',' || *q == ' ')) {
                rh[0] = 0;
                break;
            }
        snprintf(o + w, n - w,
                 "Access-Control-Allow-Methods: GET, POST, PUT, PATCH, DELETE, "
                 "OPTIONS\nAccess-Control-Allow-Headers: %s\nAccess-Control-Max-Age: 600\n",
                 *rh   ? rh
                 : any ? "*"
                       : "Content-Type, Authorization");
    }
}

/* WebSocket 은 CORS 를 거치지 않으므로 zer.cors 로 주소를 정했으면 여기서 봄 (다른 웹 페이지가 방문자의 쿠키로
 * 접속하지 못하게) · Origin 이 없는 것 (EXE · 서버) 과 같은 주소는 됨 */
static int wsOriginOk(const Conn *sv, const char *hd) {
    if (!sv->corsSet || (sv->cors && !strcmp(sv->cors, "*"))) return 1;
    char org[300] = "", host[300] = "";
    hdrGet(hd, "origin", org, sizeof org);
    if (!*org) return 1;
    hdrGet(hd, "host", host, sizeof host);
    const char *h = strstr(org, "://");
    return (h && *host && !strcmp(h + 3, host)) || originIn(sv->cors ? sv->cors : "", org);
}

static const char *mimeOf(const char *p) {
    static const char *M[][2] = {{"html", "text/html; charset=utf-8"},
                                 {"htm", "text/html; charset=utf-8"},
                                 {"css", "text/css; charset=utf-8"},
                                 {"js", "text/javascript; charset=utf-8"},
                                 {"mjs", "text/javascript; charset=utf-8"},
                                 {"json", "application/json; charset=utf-8"},
                                 {"map", "application/json; charset=utf-8"},
                                 {"txt", "text/plain; charset=utf-8"},
                                 {"md", "text/markdown; charset=utf-8"},
                                 {"xml", "application/xml; charset=utf-8"},
                                 {"svg", "image/svg+xml"},
                                 {"png", "image/png"},
                                 {"jpg", "image/jpeg"},
                                 {"jpeg", "image/jpeg"},
                                 {"gif", "image/gif"},
                                 {"webp", "image/webp"},
                                 {"avif", "image/avif"},
                                 {"ico", "image/x-icon"},
                                 {"bmp", "image/bmp"},
                                 {"wasm", "application/wasm"},
                                 {"pdf", "application/pdf"},
                                 {"zip", "application/zip"},
                                 {"mp3", "audio/mpeg"},
                                 {"ogg", "audio/ogg"},
                                 {"wav", "audio/wav"},
                                 {"m4a", "audio/mp4"},
                                 {"mp4", "video/mp4"},
                                 {"webm", "video/webm"},
                                 {"woff", "font/woff"},
                                 {"woff2", "font/woff2"},
                                 {"ttf", "font/ttf"},
                                 {"otf", "font/otf"},
                                 {NULL, NULL}};
    const char *d = strrchr(p, '.'), *sl = strrchr(p, '/');
    if (!d || (sl && d < sl)) return "application/octet-stream";
    for (int i = 0; M[i][0]; i++) {
        size_t L = strlen(M[i][0]);
        if (strlen(d + 1) == L && lowEq(d + 1, M[i][0], L)) return M[i][1];
    }
    return "application/octet-stream";
}

static int hexv(char c) {
    return c >= '0' && c <= '9'   ? c - '0'
           : c >= 'a' && c <= 'f' ? c - 'a' + 10
           : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                  : -1;
}

static int pctDecode(const char *in, size_t n, char *out,
                     size_t on) { /* %xx → 바이트 · %00 · 잘못된 꼴 · 너무 긺 = 0 */
    size_t w = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '%') {
            if (i + 2 >= n) return 0;
            int a = hexv(in[i + 1]), b = hexv(in[i + 2]);
            if (a < 0 || b < 0 || (!a && !b)) return 0;
            c = (unsigned char)(a * 16 + b);
            i += 2;
        }
        if (w + 1 >= on) return 0;
        out[w++] = (char)c;
    }
    out[w] = 0;
    return 1;
}

static int relOk(const char *rel) { /* 폴더 안의 상대 경로로 안전한지 (이름마다) */
    static const char *RES[] = {"con",  "prn",  "aux",  "nul",  "com1", "com2", "com3", "com4",
                                "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3",
                                "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9", NULL};
    for (const char *p = rel;;) {
        const char *e = strchr(p, '/');
        size_t L = e ? (size_t)(e - p) : strlen(p);
        if (!L) {
            if (!e) return 1;
            return 0;
        } /* 끝의 / 는 됨 · // 는 안 됨 */
        if (p[0] == '.' || p[L - 1] == '.' || p[L - 1] == ' ') return 0;
        for (size_t i = 0; i < L; i++) {
            unsigned char c = (unsigned char)p[i];
            if (c < 32 || c == 127 || strchr("\\:*?\"<>|", c)) return 0;
        }
        size_t bl = 0;
        while (bl < L && p[bl] != '.') bl++;
        for (int k = 0; RES[k]; k++)
            if (strlen(RES[k]) == bl && lowEq(p, RES[k], bl)) return 0;
        if (!e) return 1;
        p = e + 1;
    }
}

static SvF *svMem(SvMount *m, const char *rel) { /* 이름 차례로 정렬해 둠 */
    int lo = 0, hi = m->nf - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2, c = strcmp(m->f[mid].rel, rel);
        if (!c) return &m->f[mid];
        if (c < 0) lo = mid + 1;
        else hi = mid - 1;
    }
    return NULL;
}
#ifdef _WIN32
typedef struct _stat64 SvStat;
#define svStat(p, s) _stat64(p, s)

/* 링크 (심볼릭 · 정션 · 마운트) 를 모두 따라간 진짜 자리 — 못 알아내면 NULL */
static wchar_t *svReal(const char *p) {
    int k = MultiByteToWideChar(CP_ACP, 0, p, -1, NULL, 0);
    if (k <= 0) return NULL;
    wchar_t *w = malloc(sizeof(wchar_t) * (size_t)k), *o = NULL;
    if (!w) return NULL;
    MultiByteToWideChar(CP_ACP, 0, p, -1, w, k);
    /* BACKUP_SEMANTICS = 폴더도 열림 */
    HANDLE h = CreateFileW(w, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    DWORD n = GetFinalPathNameByHandleW(h, NULL, 0, 0);
    if (n && (o = malloc(sizeof(wchar_t) * ((size_t)n + 1)))) {
        DWORD g = GetFinalPathNameByHandleW(h, o, n + 1, 0);
        if (!g || g > n) {
            free(o);
            o = NULL;
        }
    }
    CloseHandle(h);
    return o;
}

static int svInside(const char *dir, const char *file) {
    wchar_t *d = svReal(dir), *f = svReal(file);
    int ok = 0;
    if (d && f) {
        size_t L = wcslen(d);
        while (L && d[L - 1] == L'\\') L--;
        ok = !wcsncmp(d, f, L) && f[L] == L'\\';
    }
    free(d);
    free(f);
    return ok;
}
#else
typedef struct stat SvStat;
#define svStat(p, s) stat(p, s)
#endif
/* 1 = 답함 (파일 · 304 · 301) · 0 = 이 경로의 파일이 없음 → JB 코드로 */
static int svTry(Io *io, SvMount *ms, const char *method, const char *target, const char *hd, const char *cx) {
    int head = !strcmp(method, "HEAD");
    if (!head && strcmp(method, "GET")) return 0;
    size_t tl = strcspn(target, "?#");
    char path[4096];
    if (!pctDecode(target, tl, path, sizeof path)) return 0;
    SvMount *m = NULL;
    size_t ml = 0;
    for (SvMount *k = ms; k; k = k->next) {
        size_t L = strlen(k->pre);
        int hit = L == 1 || (!strncmp(path, k->pre, L) && (path[L] == '/' || !path[L]));
        if (hit && (!m || L > ml)) {
            m = k;
            ml = L;
        }
    }
    if (!m) return 0;
    const char *r0 = path + ml;
    while (*r0 == '/') r0++;
    char rel[4200];
    snprintf(rel, sizeof rel, "%s", r0);
    if (*rel && !relOk(rel)) return 0;
    /* 끝이 / = 폴더를 물음 → index.html */
    size_t rl = strlen(rel);
    int dirReq = !rl ? path[strlen(path) - 1] == '/' : rel[rl - 1] == '/';
    if (dirReq) snprintf(rel + rl, sizeof rel - rl, "index.html");
    const unsigned char *mb = NULL;
    unsigned long long n = 0;
    FILE *f = NULL;
    char etag[64] = "";
    int isDir = 0;
    if (m->disk) {
        char full[4600];
        snprintf(full, sizeof full, "%s/%s", m->disk, rel);
        SvStat st;
        if (svStat(full, &st)) return 0;
        if (S_ISDIR(st.st_mode)) isDir = 1;
        else {
            if (!S_ISREG(st.st_mode)) return 0;
#ifdef _WIN32
            if (!svInside(m->disk, full)) return 0; /* 폴더 밖을 가리키는 링크 · 정션 */
#else
            /* 폴더 밖을 가리키는 링크 */
            {
                char rp[4096], rd[4096];
                size_t dl;
                if (!realpath(full, rp) || !realpath(m->disk, rd) || strncmp(rp, rd, dl = strlen(rd)) || rp[dl] != '/')
                    return 0;
            }
#endif
            n = (unsigned long long)st.st_size;
            snprintf(etag, sizeof etag, "\"%llx-%llx\"", n, (unsigned long long)st.st_mtime);
            if (!(f = fopen(full, "rb"))) return 0;
            /* 받은 파일을 이름만 그림으로 해 둔 실행 파일 · 웹페이지는 보내지 않음 */
            {
                extern char *jb_head_lie(const char *, const unsigned char *, size_t, size_t);
                unsigned char h[4096];
                size_t k = fread(h, 1, sizeof h, f);
                char *lie = jb_head_lie(rel, h, k, (size_t)n);
                rewind(f);
                if (lie) {
                    static volatile int told;
                    if (told < 20) {
                        told++;
                        fprintf(stderr, "⚠ 보내지 않음: %s\n", lie);
                        fflush(stderr);
                    }
                    free(lie);
                    fclose(f);
                    return 0;
                }
            }
        }
    } else {
        SvF *x = *rel ? svMem(m, rel) : NULL;
        if (x) {
            mb = x->b;
            n = x->n;
            snprintf(etag, sizeof etag, "\"%llx-%llx\"", n, x->h);
        } else {
            char ix[4300];
            snprintf(ix, sizeof ix, "%s%sindex.html", rel, *rel ? "/" : "");
            if (!dirReq && svMem(m, ix)) isDir = 1;
            else return 0;
        }
    }
    if (isDir) { /* 폴더: 끝에 / 를 붙여 다시 (상대 경로의 그림 · 스크립트가 맞게) */
        if (dirReq) return 0;
        /* //다른주소 로 보내지 않게 */
        while (tl > 1 && target[0] == '/' && (target[1] == '/' || target[1] == '\\')) {
            target++;
            tl--;
        }
        char loc[4400];
        snprintf(loc, sizeof loc, "Location: %.*s/%s", (int)tl, target, target + tl);
        srvReply(io, 301, loc, cx, (const unsigned char *)"moved", 5);
        return 1;
    }
    char inm[160] = "";
    hdrGet(hd, "if-none-match", inm, sizeof inm);
    char hh[400];
    snprintf(hh, sizeof hh, "Content-Type: %s\nETag: %s\nCache-Control: no-cache\nX-Content-Type-Options: nosniff",
             mimeOf(rel), etag);
    if (*inm && (strstr(inm, etag) || !strcmp(inm, "*"))) {
        if (f) fclose(f);
        srvHead(io, 304, hh, cx, (long long)n);
        return 1;
    }
    if (srvHead(io, 200, hh, cx, (long long)n) && !head) {
        if (mb) ioSend(io, mb, (size_t)n);
        else {
            char *b = malloc(65536);
            size_t k;
            while (b && (k = fread(b, 1, 65536, f)) > 0)
                if (!ioSend(io, b, k)) break;
            free(b);
        }
    }
    if (f) fclose(f);
    return 1;
}
