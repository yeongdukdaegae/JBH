/* n4_server.c — 서버: 연결 하나 처리 · 접속 받기
 * net.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void *connBody(Acc *xp) {
    Acc x = *xp;
    sk_t s = x.s;
    Io io0 = {s, NULL, NULL, 0}, *io = &io0;
    time_t dl = time(NULL) + SRV_DEADLINE; /* 머리 + 본문을 받는 마감 (느리게 보내기 막음) */
    skTimeout(s, SRV_DEADLINE * 1000);
    skSndTimeout(s, SRV_SNDTIMEO);
    if (x.cr) {
        io->t = tlsAccept(s, x.cr);
        if (!io->t) {
            pthread_mutex_lock(&MU);
            credDrop(x.cr);
            pthread_mutex_unlock(&MU);
            shutdown(s, 2);
            skClose(s);
            return NULL;
        }
    }
    /* 머리 (64KB 까지 · NUL 은 받지 않음) */
    int cap = 65536 + 1, n = 0, scan = 0, bad = 0;
    char *buf = malloc((size_t)cap), *end = NULL;
    while (!end && n < cap - 1) {
        if (!dlLeft(s, dl)) {
            bad = 408;
            break;
        }
        int k = ioRecv(io, buf + n, cap - 1 - n);
        if (k <= 0) {
            if (k < 0 && skTimedOut()) bad = 408;
            break;
        }
        if (memchr(buf + n, 0, (size_t)k)) {
            bad = 400;
            break;
        }
        n += k;
        buf[n] = 0;
        end = strstr(buf + scan, "\r\n\r\n");
        scan = n > 3 ? n - 3 : 0; /* 새로 받은 곳만 다시 찾음 */
    }
    if (!end) {
        if (bad == 400) srvBye(io, 400, "bad request");
        else if (bad == 408) srvBye(io, 408, "request timeout");
        else if (n >= cap - 1) srvBye(io, 431, "request header too large");
        else ioClose(io);
        free(buf);
        return NULL;
    }
    *end = 0;
    char *bodyAt = end + 4;
    int have = n - (int)(bodyAt - buf);
    char *nl = strstr(buf, "\r\n");
    if (nl) *nl = 0;
    /* 요청 줄: "방법 경로 HTTP/1.x" — 방법은 대문자 16자까지 · 경로는 / 로 시작 · 4096자까지 */
    char method[17], target[4096];
    int ml = 0;
    const char *q = buf;
    while (*q >= 'A' && *q <= 'Z' && ml < 16) method[ml++] = *q++;
    method[ml] = 0;
    if (!ml || *q != ' ') {
        srvBye(io, ml >= 16 ? 501 : 400, "bad request");
        free(buf);
        return NULL;
    }
    q++;
    const char *sp = strchr(q, ' ');
    if (!sp || *q != '/') {
        srvBye(io, 400, "bad request");
        free(buf);
        return NULL;
    }
    if ((size_t)(sp - q) >= sizeof target) {
        srvBye(io, 414, "URI too long");
        free(buf);
        return NULL;
    }
    memcpy(target, q, (size_t)(sp - q));
    target[sp - q] = 0;
    for (const char *t = target; *t; t++)
        if ((unsigned char)*t <= 32 || *t == 127) {
            srvBye(io, 400, "bad request");
            free(buf);
            return NULL;
        }
    if (strncmp(sp + 1, "HTTP/1.", 7) || !sp[8] || sp[9]) {
        srvBye(io, 400, "bad request");
        free(buf);
        return NULL;
    }
    /* 머리 → "이름: 값\n…" */
    char *hd = malloc(strlen(nl ? nl + 2 : "") + 2), *hw = hd;
    /* 줄 끝은 CRLF 만 (CR 하나 · LF 하나는 400 — 앞의 프록시와 해석이 어긋나지 않게) */
    for (const char *p = nl ? nl + 2 : ""; *p; p++) {
        if (*p == '\r') {
            if (p[1] != '\n') {
                free(hd);
                srvBye(io, 400, "bad request");
                free(buf);
                return NULL;
            }
            continue;
        }
        if (*p == '\n' && (p == (nl ? nl + 2 : "") || p[-1] != '\r')) {
            free(hd);
            srvBye(io, 400, "bad request");
            free(buf);
            return NULL;
        }
        *hw++ = *p;
    }
    *hw = 0;
    if (!hdrValid(hd) || hdrLies(hd, sp[8] != '0')) {
        free(hd);
        srvBye(io, 400, "bad request");
        free(buf);
        return NULL;
    }
    if (!addrInside(x.addr)) hdrForged(hd);
    char up[32] = "", key[128] = "", te[64] = "", ver[16] = "";
    hdrGet(hd, "upgrade", up, sizeof up);
    hdrGet(hd, "sec-websocket-key", key, sizeof key);
    hdrGet(hd, "transfer-encoding", te, sizeof te);
    hdrGet(hd, "sec-websocket-version", ver, sizeof ver);
    if (*up && lowEq(up, "websocket", 10) && *key) { /* 10 = 끝의 0 까지 */
        /* ---- WebSocket ---- (GET · 판 13 · 키는 base64 24자) */
        pendDone(&xp->pend);
        if (strcmp(method, "GET") || strcmp(ver, "13") || strlen(key) != 24 || *te || hdrLength(hd) > 0) {
            free(hd);
            free(buf);
            srvBye(io, 400, "bad websocket request");
            return NULL;
        }
        pthread_mutex_lock(&MU);
        {
            Conn *s0 = slotOf(x.sid, K_SRV);
            int ok = !s0 || wsOriginOk(s0, hd);
            if (!ok) {
                pthread_mutex_unlock(&MU);
                free(hd);
                free(buf);
                srvBye(io, 403, "origin not allowed");
                return NULL;
            }
        }
        int nws = 0;
        for (int i = 0; i < NET_MAX; i++)
            if (CN[i].kind == K_WS && CN[i].srv) nws++;
        /* WebSocket 은 HTTP 자리를 남김 */
        Conn *sv = slotOf(x.sid, K_SRV);
        Conn *c = sv && slotCount(1) < NET_ACC && nws < NET_WSMAX ? slotNew(K_WS) : NULL;
        if (c) {
            c->srv = x.sid;
            c->sk = (long long)s;
            c->tls = io->t;
            c->running = 1;
            c->method = sdup("GET");
            c->url = sdup(target);
            c->headers = hd;
            hd = NULL;
            snprintf(c->addr, sizeof c->addr, "%s", x.addr);
            c->seq = ++SEQ;
        }
        pthread_mutex_unlock(&MU);
        if (!c) {
            free(hd);
            free(buf);
            srvBye(io, 503, "server busy");
            return NULL;
        }
        char cat[200], acc[64];
        unsigned char dg[20];
        snprintf(cat, sizeof cat, "%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", key);
        sha1((const unsigned char *)cat, strlen(cat), dg);
        b64(dg, 20, acc);
        char resp[256];
        int rl = snprintf(
            resp, sizeof resp,
            "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n",
            acc);
        int ok = ioSend(io, resp, (size_t)rl);
        skTimeout(s, WS_IDLE); /* 조용하면 ping (srvWsLoop) */
        io->pre = (const unsigned char *)bodyAt;
        io->pn = have; /* 악수와 같이 온 첫 틀 */
        WArg wa = {c, io};
        pthread_t wt;
        int wok = ok && pthread_create(&wt, NULL, wsWriter, &wa) == 0;
        pthread_mutex_lock(&MU);
        c->rtt = -1;
        c->wstate = wok ? 1 : 2;
        c->ready = 1;
        if (!wok) c->wdead = 1;
        pthread_mutex_unlock(&MU);
        if (wok) {
            pthread_mutex_lock(&MU);
            int lb = srvLimBytes(x.sid), lr = srvLimRate(x.sid);
            pthread_mutex_unlock(&MU);
            srvWsLoop(c, io, lb, lr);
            pthread_mutex_lock(&MU);
            c->wexit = 1;
            pthread_cond_broadcast(&WCV);
            pthread_mutex_unlock(&MU);
            pthread_join(wt, NULL); /* 남은 것 (close 답 등) 을 보내고 끝남 · 막혀도 SO_SNDTIMEO 까지 */
        }
        free(buf);
        pthread_mutex_lock(&MU);
        c->sk = -1;
        c->tls = NULL;
        c->running = 0;
        if (c->wstate == 1) c->wstate = 2;
        if (c->released) slotFree(c);
        pthread_mutex_unlock(&MU);
        ioClose(io);
        return NULL;
    }
    if (hdrLength(hd) <= 0) pendDone(&xp->pend); /* 본문이 없으면 다 받음 */
    /* ---- CORS · 정적 파일 ---- 본문을 받기 전 · JB 코드 (차례) 를 거치지 않고 이 스레드가 바로 답함 */
    char cx[1024];
    SvMount *ms = NULL;
    pthread_mutex_lock(&MU);
    {
        Conn *sv0 = slotOf(x.sid, K_SRV);
        corsHdr(sv0, hd, !strcmp(method, "OPTIONS"), cx, sizeof cx);
        ms = sv0 ? sv0->mounts : NULL;
    }
    pthread_mutex_unlock(&MU);
    /* 브라우저의 미리 묻기 */
    if (!strcmp(method, "OPTIONS")) {
        free(hd);
        free(buf);
        srvReply(io, 204, NULL, cx, NULL, 0);
        ioClose(io);
        return NULL;
    }
    if (ms && svTry(io, ms, method, target, hd, cx)) {
        pthread_mutex_lock(&MU);
        {
            Conn *sv0 = slotOf(x.sid, K_SRV);
            if (sv0) sv0->nstatic++;
        }
        pthread_mutex_unlock(&MU);
        free(hd);
        free(buf);
        ioClose(io);
        return NULL;
    }
    /* ---- HTTP ---- */
    if (*te) {
        free(hd);
        free(buf);
        srvBye(io, 411, "Content-Length required (chunked is not supported)");
        return NULL;
    }
    long long want = hdrLength(hd);
    if (want == -2) {
        free(hd);
        free(buf);
        srvBye(io, 400, "bad Content-Length");
        return NULL;
    }
    if (want < 0) want = 0;
    pthread_mutex_lock(&MU);
    int limB = srvLimBytes(x.sid);
    pthread_mutex_unlock(&MU);
    /* jdh_srv_limit 의 최대 바이트 (없으면 16MB) */
    if (want > limB) {
        free(hd);
        free(buf);
        srvBye(io, 413, "body too large");
        return NULL;
    }
    /* 본문을 받기 전에: 자리가 있는지 · 본문 메모리 예산 (REQ_BUDGET) 을 먼저 잡음 */
    pthread_mutex_lock(&MU);
    int room = slotOf(x.sid, K_SRV) && slotCount(1) < NET_ACC && REQMEM + want <= REQ_BUDGET;
    if (room) REQMEM += want;
    pthread_mutex_unlock(&MU);
    if (!room) {
        free(hd);
        free(buf);
        srvBye(io, 503, "server busy");
        return NULL;
    }
    unsigned char *body = malloc((size_t)want + 1);
    int got = have < want ? have : (int)want;
    memcpy(body, bodyAt, (size_t)got);
    while (got < want) { /* 마감 안에 */
        if (!dlLeft(s, dl)) break;
        int k = ioRecv(io, body + got, (int)(want - got > (1 << 30) ? (1 << 30) : want - got));
        if (k <= 0) break;
        got += k;
    }
    if (got < want) {
        free(body);
        free(hd);
        free(buf);
        pthread_mutex_lock(&MU);
        REQMEM -= want;
        pthread_mutex_unlock(&MU);
        srvBye(io, 408, "request timeout");
        return NULL;
    }
    body[want] = 0;
    free(buf);
    pendDone(&xp->pend);
    pthread_mutex_lock(&MU);
    Conn *sv = slotOf(x.sid, K_SRV);
    Conn *c = sv && slotCount(1) < NET_ACC ? slotNew(K_REQ) : NULL;
    if (c) {
        c->srv = x.sid;
        c->method = sdup(method);
        c->url = sdup(target);
        c->headers = hd;
        hd = NULL;
        c->req = body;
        body = NULL;
        c->reqn = (int)want;
        snprintf(c->addr, sizeof c->addr, "%s", x.addr);
        c->seq = ++SEQ;
        c->ready = 1;
        c->running = 1;
        c->tReady = msNow();
        struct timespec ts;
        ts.tv_sec = time(NULL) + 30;
        ts.tv_nsec = 0;
        while (!c->done && time(NULL) < ts.tv_sec) pthread_cond_timedwait(&CV, &MU, &ts);
    }
    int had = c != NULL, done = c && c->done, st = done ? c->rst : 503, rn = done ? c->rn : 0;
    char *rh = done ? c->rhead : NULL;
    unsigned char *rb = done ? c->rbody : NULL;
    if (c) {
        c->rhead = NULL;
        c->rbody = NULL;
        c->running = 0;
        slotFree(c);
    }
    REQMEM -= want;
    pthread_mutex_unlock(&MU);
    free(hd);
    free(body);
    if (done) srvReply(io, st, rh, cx, rb, rn); /* 받지 않는 클라이언트면 SO_SNDTIMEO 에서 끝남 */
    else {
        const char *m = had ? "no response" : "server busy";
        srvReply(io, 503, NULL, cx, (const unsigned char *)m, (int)strlen(m));
    }
    free(rh);
    free(rb);
    ioClose(io);
    return NULL;
}

static void *connThread(void *a) {
    Acc x = *(Acc *)a;
    free(a);
    connBody(&x);
    pendDone(&x.pend);
    pthread_mutex_lock(&MU);
    ACTIVE--;
    pthread_mutex_unlock(&MU);
    return NULL;
}

static void tlsMaybeReload(Conn *sv);

static void *srvThread(void *a) {
    Conn *sv = a;
    sk_t L = (sk_t)sv->sk;
    int sid = sv->id;
    for (;;) {
        struct sockaddr_in ad;
        sklen_t al = sizeof ad;
        sk_t k = accept(L, (struct sockaddr *)&ad, &al);
        pthread_mutex_lock(&MU);
        int stop = sv->released;
        pthread_mutex_unlock(&MU);
        if (k == SK_BAD) {
            if (stop) break;
            skSleep(20);
            continue;
        }
        if (stop) {
            skClose(k);
            break;
        }
        unsigned ipv = ntohl(ad.sin_addr.s_addr);
        pthread_mutex_lock(&MU);
        int lr = sv->limRate, over = lr > 0 && rateHit(sid, ipv, lr),
            pat = over || ACTIVE >= NET_PEND ? -1 : pendAdd(ipv), full = pat < 0;
        if (!full) ACTIVE++;
        pthread_mutex_unlock(&MU);
        /* 접속이 너무 많음 (전체 · 또는 이 IP 의 초당 횟수) — 스레드 · 메모리를 쓰기 전에 닫음 */
        if (full) {
            shutdown(k, 2);
            skClose(k);
            continue;
        }
        tlsMaybeReload(sv);
        Acc *x = malloc(sizeof *x);
        x->s = k;
        x->sid = sid;
        x->pend = pat;
        pthread_mutex_lock(&MU);
        x->cr = sv->cred;
        if (x->cr) x->cr->ref++;
        pthread_mutex_unlock(&MU);
        const unsigned char *ip = (const unsigned char *)&ad.sin_addr;
        snprintf(x->addr, sizeof x->addr, "%u.%u.%u.%u:%u", ip[0], ip[1], ip[2], ip[3], (unsigned)ntohs(ad.sin_port));
        pthread_t t;
        pthread_attr_t at;
        pthread_attr_init(&at);
        pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&t, &at, connThread, x)) {
            pthread_mutex_lock(&MU);
            credDrop(x->cr);
            ACTIVE--;
            PENDIP[pat] = 0;
            pthread_mutex_unlock(&MU);
            free(x);
            skClose(k);
        }
        pthread_attr_destroy(&at);
    }
#ifndef _WIN32
    skClose(L);
#endif
    pthread_mutex_lock(&MU);
    sv->running = 0;
    credDrop(sv->cred);
    slotFree(sv);
    pthread_mutex_unlock(&MU);
    return NULL;
}

static int srvOpen(int port, int flags, TCred *cr) { /* cr 은 넘겨받음 (실패하면 버림) */
    if (port < 0 || port > 65535 || !skInit()) {
        pthread_mutex_lock(&MU);
        credDrop(cr);
        pthread_mutex_unlock(&MU);
        return 0;
    }
    sk_t L = socket(AF_INET, SOCK_STREAM, 0);
    if (L == SK_BAD) {
        pthread_mutex_lock(&MU);
        credDrop(cr);
        pthread_mutex_unlock(&MU);
        return 0;
    }
#ifndef _WIN32
    /* 닫은 접속 (TIME_WAIT) 이 남아도 다시 열 수 있게 · Windows 는 기본이 그럼 */
    {
        int one = 1;
        setsockopt(L, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    }
#endif
    struct sockaddr_in ad;
    memset(&ad, 0, sizeof ad);
    ad.sin_family = AF_INET;
    ad.sin_port = htons((unsigned short)port);
    ad.sin_addr.s_addr = htonl((flags & 1) ? INADDR_LOOPBACK : INADDR_ANY);
    if (bind(L, (struct sockaddr *)&ad, sizeof ad) || listen(L, 64)) {
        skClose(L);
        pthread_mutex_lock(&MU);
        credDrop(cr);
        pthread_mutex_unlock(&MU);
        return 0;
    }
    sklen_t al = sizeof ad;
    getsockname(L, (struct sockaddr *)&ad, &al);
    pthread_mutex_lock(&MU);
    Conn *c = slotCount(2) < NET_SRV ? slotNew(K_SRV) : NULL;
    int id = 0;
    if (c) {
        c->sk = (long long)L;
        c->port = ntohs(ad.sin_port);
        c->cred = cr;
        cr = NULL;
        id = c->id;
        if (!spawn(srvThread, c)) {
            cr = c->cred;
            c->cred = NULL;
            slotFree(c);
            id = 0;
        }
    }
    credDrop(cr);
    pthread_mutex_unlock(&MU);
    if (!id) skClose(L);
    return id;
}
