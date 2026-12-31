/* n5_api.c — 서버와 요청의 바깥 창구 (jdh_srv_* · jdh_http_*)
 * net.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

int jdh_srv_listen(int port, int flags) { return srvOpen(port, flags, NULL); }

/* https · wss: .pfx (인증서 + 개인 키) — 프로젝트 파일 (EXE 에 들어 있는 것) → 디스크 (절대 경로 · 지금 폴더 · 실행
 * 파일 폴더 기준) */
extern const unsigned char *proj_bytes(const char *path, size_t *len);
extern const char *JB_EXE_DIR;

static unsigned char *diskRead(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long L = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (L <= 0 || L > (16 << 20)) {
        fclose(f);
        return NULL;
    }
    unsigned char *b = malloc((size_t)L);
    *n = fread(b, 1, (size_t)L, f);
    fclose(f);
    return b;
}

/* 인증서 파일 읽기 — 프로젝트 파일 (EXE 에 든 것 · *disk = NULL) → 디스크 (지금 폴더 · 절대 경로 → 실행 파일 폴더 ·
 * *disk = 읽은 경로) */
static unsigned char *credRead(const char *p, size_t *n, char **disk) {
    *disk = NULL;
    size_t pn = 0;
    const unsigned char *pb = proj_bytes(p, &pn);
    if (pb) {
        unsigned char *b = malloc(pn ? pn : 1);
        memcpy(b, pb, pn);
        *n = pn;
        return b;
    }
    unsigned char *b = diskRead(p, n);
    if (b) {
        *disk = sdup(p);
        return b;
    }
    int abs = p[0] == '/' || p[0] == '\\' || (p[0] && p[1] == ':');
    if (!abs && JB_EXE_DIR) {
        char full[4096];
        snprintf(full, sizeof full, "%s/%s", JB_EXE_DIR, p);
        if ((b = diskRead(full, n))) {
            *disk = sdup(full);
            return b;
        }
    }
    return NULL;
}

static int isPem(const unsigned char *b, size_t n) { /* 앞 4KB 안에 "-----BEGIN " 이 있으면 PEM */
    for (size_t i = 0; i + 11 <= n && i < 4096; i++)
        if (!memcmp(b + i, "-----BEGIN ", 11)) return 1;
    return 0;
}

static long long mtimeOf(const char *p) {
    struct stat st;
    return p && !stat(p, &st) ? (long long)st.st_mtime : -1;
}

static void wipeFree(unsigned char *b, size_t n) {
    if (b) {
        memset(b, 0, n);
        free(b);
    }
}

/* a = .pfx (b = 비밀번호) 또는 PEM 인증서 (b = PEM 개인 키 파일) — *pem = PEM 인지 · da · db = 디스크에서 읽은 경로
 * (다시 읽기 · 없으면 NULL) */
static TCred *credLoad(const char *a, const char *b, int *pem, char **da, char **db) {
    *pem = 0;
    *da = *db = NULL;
    TLS_WHY[0] = 0;
    size_t n = 0;
    unsigned char *x = credRead(a, &n, da);
    if (!x) {
        tlsWhy("인증서 파일이 없음", 0);
        return NULL;
    }
    TCred *cr = NULL;
    if (isPem(x, n)) {
        *pem = 1;
        size_t kn = 0;
        unsigned char *k = b && *b ? credRead(b, &kn, db) : NULL;
        if (k) {
            cr = credPem(x, n, k, kn);
            wipeFree(k, kn);
        } else tlsWhy("개인 키 파일이 없음", 0);
    } else if (!(cr = credNew(x, n, b)) && !TLS_WHY[0])
        tlsWhy(".pfx 를 열지 못함 (비밀번호가 틀렸거나 .pfx 가 아님)", 0);
    wipeFree(x, n);
    return cr;
}

/* 인증서 파일을 다시 볼 간격 (초 · 시험용으로 바꿀 수 있음) */
static int tlsRecheck(void) {
    const char *e = getenv("JB_TLS_RECHECK");
    int v = e ? atoi(e) : 0;
    return v > 0 ? v : 3600;
}

/* 접속을 받을 때 · tlsRecheck 초마다 디스크의 인증서 파일이 바뀌었는지 보고 바뀌었으면 새 접속부터 새 인증서 (Let's
 *   Encrypt 는 90일마다 바뀜 · 서버를 다시 켜지 않음)
 *   새 것을 못 읽으면 (쓰는 도중 · 짝이 안 맞음) 옛 것을 계속 쓰고 다음에 다시 봄 · 이미 열린 연결은 옛 인증서로 끝까지 */
static void tlsMaybeReload(Conn *sv) {
    long long now = (long long)time(NULL);
    pthread_mutex_lock(&MU);
    if (!sv->tlsA || now - sv->tlsChk < tlsRecheck()) {
        pthread_mutex_unlock(&MU);
        return;
    }
    sv->tlsChk = now;
    char *a = sdup(sv->tlsA), *b = sv->tlsB ? sdup(sv->tlsB) : NULL;
    int pem = sv->tlsPem;
    long long ma = sv->tlsMa, mb = sv->tlsMb;
    pthread_mutex_unlock(&MU);
    long long na = mtimeOf(a), nb = pem ? mtimeOf(b) : -1;
    if (na >= 0 && (na != ma || nb != mb)) {
        int p2;
        char *da, *db;
        TCred *cr = credLoad(a, b, &p2, &da, &db);
        pthread_mutex_lock(&MU);
        if (cr) {
            TCred *old = sv->cred;
            sv->cred = cr;
            credDrop(old);
            sv->tlsMa = na;
            sv->tlsMb = nb;
            sv->tlsReloads++;
        }
        pthread_mutex_unlock(&MU);
        free(da);
        free(db);
    }
    free(a);
    if (b) {
        memset(b, 0, strlen(b));
        free(b);
    }
}

/* a = 인증서 (.pfx 또는 PEM 인증서 · fullchain.pem) · b = .pfx 의 비밀번호 또는 PEM 개인 키 파일 (privkey.pem) —
 * 내용으로 구분 */
int jdh_srv_listen_tls(int port, int flags, const char *a, const char *b) {
    if (!a || !*a) return 0;
    int pem;
    char *da, *db;
    TCred *cr = credLoad(a, b, &pem, &da, &db);
    if (!cr) {
        free(da);
        free(db);
        return 0;
    }
    int id = srvOpen(port, flags, cr);
    pthread_mutex_lock(&MU);
    Conn *c = id ? slotOf(id, K_SRV) : NULL;
    if (c && da && (!pem || db)) { /* 디스크에서 읽은 것만 다시 읽음 (EXE 에 든 것은 바뀌지 않음) */
        c->tlsA = da;
        da = NULL;
        c->tlsPem = pem;
        c->tlsB = pem ? db : (b ? sdup(b) : NULL);
        if (pem) db = NULL;
        c->tlsMa = mtimeOf(c->tlsA);
        c->tlsMb = pem ? mtimeOf(c->tlsB) : -1;
        c->tlsChk = (long long)time(NULL);
    }
    pthread_mutex_unlock(&MU);
    free(da);
    free(db);
    return id;
}

int jdh_srv_tls_reloads(int sid) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(sid, K_SRV);
    int n = c ? c->tlsReloads : 0;
    pthread_mutex_unlock(&MU);
    return n;
}

/* 디도스 막기 (라이브러리 코드에서 설정): max_bytes = HTTP 본문 · WebSocket 메시지 최대 바이트 (0 = 기본 16MB · 1 ~ 16MB)
 *   per_sec = 보낸 곳 (IP) 마다 초당 새 접속 수 · WebSocket 연결마다 초당 틀 수 (0 = 제한 없음) — 넘으면 접속은 바로
 *     끊고 WebSocket 은 1008 로 닫음 */
int jdh_srv_limit(int sid, int max_bytes, int per_sec) {
    if (max_bytes < 0 || max_bytes > NET_CAP || per_sec < 0) return 0;
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(sid, K_SRV);
    if (c) {
        c->limBytes = max_bytes;
        c->limRate = per_sec;
    }
    pthread_mutex_unlock(&MU);
    return c != NULL;
}

/* zer.cors: origins NULL = 기본 ("*") · "" = 끔 · "https://a.com https://b.com" = 그 주소만 */
int jdh_srv_cors(int sid, const char *origins) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(sid, K_SRV);
    if (c) {
        free(c->cors);
        c->cors = origins ? sdup(origins) : NULL;
        c->corsSet = origins != NULL;
    }
    pthread_mutex_unlock(&MU);
    return c != NULL;
}

/* zer.serve: pre = "/" · "/static" (끝에 / 없음) · disk = 절대 경로 (디스크) 또는 NULL (메모리: rels · bufs · lens 를
 *   nf 개 — bufs 는 끝까지 살아 있어야 함)
 *   같은 pre 를 다시 부르면 바꿈 (옛 것은 목록에서만 뺌) */
static int svCmp(const void *a, const void *b) { return strcmp(((const SvF *)a)->rel, ((const SvF *)b)->rel); }

int jdh_srv_serve(int sid, const char *pre, const char *disk, int nf, const char *const *rels,
                  const unsigned char *const *bufs, const size_t *lens) {
    if (!pre || pre[0] != '/' || nf < 0) return 0;
    SvMount *m = calloc(1, sizeof *m);
    m->pre = sdup(pre);
    m->disk = disk ? sdup(disk) : NULL;
    if (nf) m->f = calloc((size_t)nf, sizeof(SvF));
    for (int i = 0; i < nf; i++) {
        /* FNV-1a (ETag) */
        unsigned long long h = 1469598103934665603ULL;
        for (size_t k = 0; k < lens[i]; k++) {
            h ^= bufs[i][k];
            h *= 1099511628211ULL;
        }
        m->f[i].rel = sdup(rels[i]);
        m->f[i].b = bufs[i];
        m->f[i].n = lens[i];
        m->f[i].h = h;
    }
    m->nf = nf;
    if (nf > 1) qsort(m->f, (size_t)nf, sizeof(SvF), svCmp);
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(sid, K_SRV);
    if (c) {
        for (SvMount **pp = &c->mounts; *pp; pp = &(*pp)->next)
            if (!strcmp((*pp)->pre, pre)) {
                *pp = (*pp)->next;
                break;
            }
        m->next = c->mounts;
        c->mounts = m;
    }
    pthread_mutex_unlock(&MU);
    return c != NULL;
}

long long jdh_srv_static_count(int sid) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(sid, K_SRV);
    long long r = c ? c->nstatic : 0;
    pthread_mutex_unlock(&MU);
    return r;
}

int jdh_srv_port(int sid) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(sid, K_SRV);
    int r = c ? c->port : 0;
    pthread_mutex_unlock(&MU);
    return r;
}

void jdh_srv_close(int sid) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(sid, K_SRV);
    if (c) {
        c->released = 1;
#ifdef _WIN32
        closesocket((sk_t)c->sk); /* accept 가 깨어남 */
#else
        shutdown((sk_t)c->sk, SHUT_RDWR);
#endif
    }
    pthread_mutex_unlock(&MU);
}

static int srvTake(int sid, int kind) {
    pthread_mutex_lock(&MU);
    Conn *best = NULL;
    if (slotOf(sid, K_SRV))
        for (int i = 0; i < NET_MAX; i++) {
            Conn *c = &CN[i];
            if (c->kind == kind && c->srv == sid && c->ready && !c->taken && !c->released &&
                (!best || c->seq < best->seq))
                best = c;
        }
    int r = 0;
    if (best) {
        best->taken = 1;
        r = best->id;
    }
    pthread_mutex_unlock(&MU);
    return r;
}

int jdh_srv_next(int sid) { return srvTake(sid, K_REQ); }

int jdh_srv_ws(int sid) { return srvTake(sid, K_WS); }

static Conn *accOf(int id) { /* MU 를 잡은 채로 — 꺼낸 요청 · 서버가 받은 WebSocket */
    Conn *c = slotOf(id, K_REQ);
    if (c && c->taken && !c->done) return c;
    c = slotOf(id, K_WS);
    return c && c->srv && c->taken ? c : NULL;
}

int jdh_req_info(int id, int what, char *out, int n) {
    pthread_mutex_lock(&MU);
    Conn *c = accOf(id);
    int r = -1;
    if (c) {
        const char *v = what == 0   ? c->method
                        : what == 1 ? c->url
                        : what == 2 ? c->headers
                        : what == 3 ? c->addr
                                    : NULL;
        if (v) {
            r = (int)strlen(v);
            if (out && n > 0) snprintf(out, (size_t)n, "%s", v);
        }
    }
    pthread_mutex_unlock(&MU);
    return r;
}

int jdh_req_size(int rid) {
    pthread_mutex_lock(&MU);
    Conn *c = accOf(rid);
    int r = c && c->kind == K_REQ ? c->reqn : 0;
    pthread_mutex_unlock(&MU);
    return r;
}

int jdh_req_read(int rid, int offset, void *buf, int n) {
    pthread_mutex_lock(&MU);
    Conn *c = accOf(rid);
    int k = 0;
    if (c && c->kind == K_REQ && offset >= 0 && offset < c->reqn && n > 0 && buf) {
        k = c->reqn - offset < n ? c->reqn - offset : n;
        memcpy(buf, c->req + offset, (size_t)k);
    }
    pthread_mutex_unlock(&MU);
    return k;
}

#define LAT_N 1024
#define SLOW_WARN_MS 200

int jdh_req_respond(int rid, int status, const char *headers, const void *body, int n) {
    if (status < 100 || status > 599 || n < 0 || n > NET_CAP || (n && !body)) return 0;
    char warn[320] = "";
    pthread_mutex_lock(&MU);
    Conn *c = accOf(rid);
    int r = 0;
    if (c && c->kind == K_REQ) {
        c->rst = status;
        c->rhead = headers ? sdup(headers) : NULL;
        c->rn = n;
        if (n) {
            c->rbody = malloc((size_t)n);
            memcpy(c->rbody, body, (size_t)n);
        }
        c->done = 1;
        r = 1;
        pthread_cond_broadcast(&CV);
        Conn *sv = c->tReady ? slotOf(c->srv, K_SRV) : NULL;
        if (sv) { /* 받은 때부터 답할 때까지 (JB 코드의 차례를 기다린 시간 포함) */
            long long now = msNow();
            int dt = (int)(now - c->tReady);
            if (dt < 0) dt = 0;
            if (!sv->lat) sv->lat = calloc(LAT_N, sizeof(int));
            sv->lat[sv->latAt] = dt;
            sv->latAt = (sv->latAt + 1) % LAT_N;
            if (sv->nlat < LAT_N) sv->nlat++;
            char path[160];
            snprintf(path, sizeof path, "%s %s", c->method ? c->method : "", c->url ? c->url : "");
            char *q = strchr(path, '?');
            if (q) *q = 0;
            if (dt >= sv->slowMs) {
                sv->slowMs = dt;
                snprintf(sv->slowPath, sizeof sv->slowPath, "%s", path);
            }
            if (dt >= SLOW_WARN_MS && now - sv->warnAt >= 1000) {
                sv->warnAt = now;
                snprintf(
                    warn, sizeof warn,
                    "⚠ %s 처리 %dms — %dms 를 넘으면 그동안 다른 요청이 기다립니다 (zer.stats 의 p95Ms · slowPath)",
                    path, dt, SLOW_WARN_MS);
            }
        }
    }
    pthread_mutex_unlock(&MU);
    if (warn[0]) {
        printf("%s\n", warn);
        fflush(stdout);
    }
    return r;
}

static int intCmp(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    return (x > y) - (x < y);
}

/* 최근 요청 (1024 개까지) 의 평균 · 95번째 백분위 · 가장 느린 것 (ms) — 돌려주는 값 = 잰 요청 수 */
int jdh_srv_timing(int sid, int *avg, int *p95, int *slow, char *path, int pn) {
    *avg = *p95 = *slow = 0;
    if (path && pn > 0) path[0] = 0;
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(sid, K_SRV);
    int n = c ? c->nlat : 0;
    int *v = n ? malloc(sizeof(int) * (size_t)n) : NULL;
    if (n) {
        memcpy(v, c->lat, sizeof(int) * (size_t)n);
        *slow = c->slowMs;
        if (path && pn > 0) snprintf(path, (size_t)pn, "%s", c->slowPath);
    }
    pthread_mutex_unlock(&MU);
    if (n) {
        long long sum = 0;
        for (int i = 0; i < n; i++) sum += v[i];
        qsort(v, (size_t)n, sizeof(int), intCmp);
        *avg = (int)(sum / n);
        *p95 = v[(n * 95 + 99) / 100 - 1];
    }
    free(v);
    return n;
}

/* ================= jdh.h 의 함수 ================= */
/* 주소에 줄바꿈 등이 있으면 머리를 끼워 넣을 수 있음 */
static int urlClean(const char *u) {
    for (; *u; u++)
        if ((unsigned char)*u < 32 || *u == 127) return 0;
    return 1;
}

int jdh_http_request(const char *method, const char *url, const char *headers, const void *body, int n) {
    if (!url || !(startsWith(url, "http://") || startsWith(url, "https://")) || strlen(url) > 3900 || !urlClean(url) ||
        n < 0 || n > NET_CAP)
        return 0;
    if (!method || !*method || strlen(method) > 12) return 0;
    pthread_mutex_lock(&MU);
    Conn *c = slotCount(0) < NET_CLI ? slotNew(K_HTTP) : NULL;
    int id = 0;
    if (c) {
        c->method = sdup(method);
        c->url = sdup(url);
        c->headers = sdup(headers);
        c->reqn = body ? n : 0;
        if (c->reqn) {
            c->req = malloc(c->reqn);
            memcpy(c->req, body, c->reqn);
        }
        id = c->id;
        if (!spawn(httpThread, c)) {
            slotFree(c);
            id = 0;
        }
    }
    pthread_mutex_unlock(&MU);
    return id;
}

int jdh_http_status(int id) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(id, K_HTTP);
    int r = c ? c->status : 0;
    pthread_mutex_unlock(&MU);
    return r;
}

int jdh_http_size(int id) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(id, K_HTTP);
    int r = c && c->status > 0 ? c->blen : 0;
    pthread_mutex_unlock(&MU);
    return r;
}

int jdh_http_read(int id, int offset, void *buf, int n) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(id, K_HTTP);
    int k = 0;
    if (c && c->status > 0 && offset >= 0 && offset < c->blen && n > 0 && buf) {
        k = c->blen - offset < n ? c->blen - offset : n;
        memcpy(buf, c->body + offset, k);
    }
    pthread_mutex_unlock(&MU);
    return k;
}

void jdh_http_close(int id) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(id, K_HTTP);
    if (c) {
        if (c->running) c->released = 1;
        else slotFree(c);
    }
    pthread_mutex_unlock(&MU);
}

/* 하위 프로토콜을 붙여 (Locmitt 의 MQTT 중계) — 라이브러리 기능 (jdh.h) 은 아님 */
int jdh_ws_open_proto(const char *url, const char *proto) {
    if (!url || !(startsWith(url, "ws://") || startsWith(url, "wss://")) || strlen(url) > 3900 || !urlClean(url) ||
        (proto && (strlen(proto) > 100 || !urlClean(proto))))
        return 0;
    pthread_mutex_lock(&MU);
    Conn *c = slotCount(0) < NET_CLI ? slotNew(K_WS) : NULL;
    int id = 0;
    if (c) {
        c->url = sdup(url);
        c->proto = proto && *proto ? sdup(proto) : NULL;
        c->rtt = -1;
        id = c->id;
        if (!spawn(wsThread, c)) {
            slotFree(c);
            id = 0;
        }
    }
    pthread_mutex_unlock(&MU);
    return id;
}

int jdh_ws_open(const char *url) { return jdh_ws_open_proto(url, NULL); }

int jdh_ws_state(int id) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(id, K_WS);
    int r = c ? c->wstate : -1;
    pthread_mutex_unlock(&MU);
    return r;
}

int jdh_ws_send(int id, const void *data, int n, int text) {
    if (n < 0 || n > NET_CAP || (n && !data)) return 0;
    /* 서버 쪽은 큐에 넣기만 (게임 스레드가 막히지 않음) */
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(id, K_WS);
    int r = c && c->wstate == 1 &&
            (c->srv ? (c->sk != -1 && outPush(c, text ? 1 : 2, data, n, 0)) : wsSendRaw(c, data, n, text));
    pthread_mutex_unlock(&MU);
    return r;
}

/* 서버 WebSocket 에 핑 (보낸 시각을 실어) · 마지막으로 잰 핑 (ms · -1 = 모름) — peer.c (zer.ping) 만 씀 · 라이브러리
 * 기능 (jdh.h) 은 아님 */
int jdh_ws_ping(int id) {
    unsigned char b[8];
    long long t = msNow();
    for (int i = 7; i >= 0; i--) {
        b[i] = (unsigned char)(t & 255);
        t >>= 8;
    }
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(id, K_WS);
    int r = c && c->srv && c->wstate == 1 && c->sk != -1 && outPush(c, 9, b, 8, 0);
    pthread_mutex_unlock(&MU);
    return r;
}

int jdh_ws_rtt(int id) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(id, K_WS);
    int r = c ? c->rtt : -1;
    pthread_mutex_unlock(&MU);
    return r;
}

int jdh_ws_peek(int id) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(id, K_WS);
    int r = c && c->head ? c->head->n : -1;
    pthread_mutex_unlock(&MU);
    return r;
}

int jdh_ws_recv(int id, void *buf, int n) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(id, K_WS);
    int r = -1;
    if (c && c->head) {
        Msg *m = c->head;
        r = m->n;
        if (buf && n > 0) memcpy(buf, m->b, m->n < n ? m->n : n);
        c->head = m->next;
        if (!c->head) c->tail = NULL;
        c->qbytes -= m->n;
        free(m->b);
        free(m);
    }
    pthread_mutex_unlock(&MU);
    return r;
}

void jdh_ws_close(int id) {
    pthread_mutex_lock(&MU);
    Conn *c = slotOf(id, K_WS);
    /* close 틀을 보낸 뒤 쓰기 스레드가 닫음 */
    if (c && c->srv) {
        if (c->running) {
            c->released = 1;
            if (c->sk != -1 && !outPush(c, 8, "\x03\xe8", 2, 1)) shutdown((sk_t)c->sk, 2);
        } else slotFree(c);
    } else if (c) {
        if (c->running) {
            c->released = 1;
            wsShut(c);
        } else slotFree(c);
    }
    pthread_mutex_unlock(&MU);
}
