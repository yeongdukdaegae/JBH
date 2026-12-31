/* 리눅스 (Windows 가 아닌 곳) 의 TLS — 시스템 OpenSSL (libssl.so.3 · 없으면 .so.1.1) 을 실행 중에 불러 씀 (dlopen)
 *   실행 파일에는 넣지 않음 (크기 그대로) · 없으면 https · wss 만 안 됨 (평문 http · ws 는 그대로)
 *   net.c 만 include 함. 클라이언트 (https · wss) 와 서버 (.pfx = PKCS#12) 가 같은 층 (Ts) 을 씀.
 *   한 연결을 읽는 스레드와 쓰는 스레드가 같이 쓰므로 (WebSocket) SSL 호출은 연결마다 자물쇠 안에서만 · 소켓은 막히지
 *     않게 (O_NONBLOCK) 두고 poll 로 기다림 */
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>

typedef struct {
    int tried, ok;
    char err[160];
    void *(*TLS_client_method)(void);
    void *(*TLS_server_method)(void);
    void *(*CTX_new)(const void *);
    void (*CTX_free)(void *);
    int (*CTX_set_default_verify_paths)(void *);
    void (*CTX_set_verify)(void *, int, void *);
    long (*CTX_ctrl)(void *, int, long, void *);
    int (*CTX_use_certificate)(void *, void *);
    int (*CTX_use_PrivateKey)(void *, void *);
    int (*CTX_check_private_key)(const void *);
    void *(*SSL_new)(void *);
    void (*SSL_free)(void *);
    int (*set_fd)(void *, int);
    int (*SSL_connect)(void *);
    int (*SSL_accept)(void *);
    int (*SSL_read)(void *, void *, int);
    int (*SSL_write)(void *, const void *, int);
    int (*SSL_shutdown)(void *);
    int (*get_error)(const void *, int);
    long (*SSL_ctrl)(void *, int, long, void *);
    int (*set1_host)(void *, const char *);
    long (*get_verify_result)(const void *);
    /* libcrypto: .pfx 읽기 */
    void *(*d2i_PKCS12)(void **, const unsigned char **, long);
    int (*PKCS12_parse)(void *, const char *, void **, void **, void **);
    void (*PKCS12_free)(void *);
    void (*X509_free)(void *);
    void (*EVP_PKEY_free)(void *);
    int (*sk_num)(const void *);
    void *(*sk_value)(const void *, int);
    void (*sk_free)(void *);
    void (*ERR_clear)(void);
    /* libcrypto: PEM (인증서 체인 · 개인 키) */
    void *(*BIO_new_mem_buf)(const void *, int);
    int (*BIO_free)(void *);
    void *(*PEM_read_bio_X509)(void *, void **, void *, void *);
    void *(*PEM_read_bio_PrivateKey)(void *, void **, void *, void *);
} OsslApi;

static OsslApi OS;
static pthread_mutex_t OSMU = PTHREAD_MUTEX_INITIALIZER;

static int osslLoad(void) {
    pthread_mutex_lock(&OSMU);
    if (!OS.tried) {
        OS.tried = 1;
        /* OpenSSL 은 MSG_NOSIGNAL 없이 보냄 — 닫힌 연결에 쓰면 프로그램이 통째로 끝나지 않게 (오류로 돌려받음) */
        signal(SIGPIPE, SIG_IGN);
#ifdef __APPLE__
        /* 맥: 시스템 libssl 을 열면 프로세스가 멈춤 (Apple 이 막음) → Homebrew · MacPorts 의 OpenSSL 3 만 */
        static const char *SL[] = {"/opt/homebrew/opt/openssl@3/lib/libssl.3.dylib",
                                   "/usr/local/opt/openssl@3/lib/libssl.3.dylib", "/opt/local/lib/libssl.3.dylib"},
                          *CL[] = {"/opt/homebrew/opt/openssl@3/lib/libcrypto.3.dylib",
                                   "/usr/local/opt/openssl@3/lib/libcrypto.3.dylib",
                                   "/opt/local/lib/libcrypto.3.dylib"};
#else
        static const char *SL[] = {"libssl.so.3", "libssl.so.1.1", "libssl.so"},
                          *CL[] = {"libcrypto.so.3", "libcrypto.so.1.1", "libcrypto.so"};
#endif
        void *s = NULL, *c = NULL;
        /* 같은 판끼리 (3 + 3 · 1.1 + 1.1) */
        for (int i = 0; i < 3 && !s; i++) {
            c = dlopen(CL[i], RTLD_NOW | RTLD_GLOBAL);
            if (c) {
                s = dlopen(SL[i], RTLD_NOW);
                if (!s) {
                    dlclose(c);
                    c = NULL;
                }
            }
        }
#ifdef __APPLE__
        if (!s)
            snprintf(OS.err, sizeof OS.err,
                     "https · wss 를 쓰려면 OpenSSL 3 이 필요합니다 (터미널에서: brew install openssl@3)");
#else
        if (!s)
            snprintf(OS.err, sizeof OS.err,
                     "https · wss 를 쓰려면 OpenSSL 이 필요합니다 (libssl.so.3 — 예: sudo apt install libssl3)");
#endif
        else {
            int miss = 0;
#define OSF(f, lib, name) \
    do { \
        *(void **)&OS.f = dlsym(lib, name); \
        if (!OS.f) { \
            miss = 1; \
            snprintf(OS.err, sizeof OS.err, "OpenSSL 에 %s 가 없습니다", name); \
        } \
    } while (0)
            OSF(TLS_client_method, s, "TLS_client_method");
            OSF(TLS_server_method, s, "TLS_server_method");
            OSF(CTX_new, s, "SSL_CTX_new");
            OSF(CTX_free, s, "SSL_CTX_free");
            OSF(CTX_set_default_verify_paths, s, "SSL_CTX_set_default_verify_paths");
            OSF(CTX_set_verify, s, "SSL_CTX_set_verify");
            OSF(CTX_ctrl, s, "SSL_CTX_ctrl");
            OSF(CTX_use_certificate, s, "SSL_CTX_use_certificate");
            OSF(CTX_use_PrivateKey, s, "SSL_CTX_use_PrivateKey");
            OSF(CTX_check_private_key, s, "SSL_CTX_check_private_key");
            OSF(SSL_new, s, "SSL_new");
            OSF(SSL_free, s, "SSL_free");
            OSF(set_fd, s, "SSL_set_fd");
            OSF(SSL_connect, s, "SSL_connect");
            OSF(SSL_accept, s, "SSL_accept");
            OSF(SSL_read, s, "SSL_read");
            OSF(SSL_write, s, "SSL_write");
            OSF(SSL_shutdown, s, "SSL_shutdown");
            OSF(get_error, s, "SSL_get_error");
            OSF(SSL_ctrl, s, "SSL_ctrl");
            OSF(set1_host, s, "SSL_set1_host");
            OSF(get_verify_result, s, "SSL_get_verify_result");
            OSF(d2i_PKCS12, c, "d2i_PKCS12");
            OSF(PKCS12_parse, c, "PKCS12_parse");
            OSF(PKCS12_free, c, "PKCS12_free");
            OSF(X509_free, c, "X509_free");
            OSF(EVP_PKEY_free, c, "EVP_PKEY_free");
            OSF(sk_num, c, "OPENSSL_sk_num");
            OSF(sk_value, c, "OPENSSL_sk_value");
            OSF(sk_free, c, "OPENSSL_sk_free");
            OSF(ERR_clear, c, "ERR_clear_error");
            OSF(BIO_new_mem_buf, c, "BIO_new_mem_buf");
            OSF(BIO_free, c, "BIO_free");
            OSF(PEM_read_bio_X509, c, "PEM_read_bio_X509");
            OSF(PEM_read_bio_PrivateKey, c, "PEM_read_bio_PrivateKey");
#undef OSF
            OS.ok = !miss;
        }
    }
    int ok = OS.ok;
    pthread_mutex_unlock(&OSMU);
    return ok;
}

const char *jb_tls_error(void) {
    osslLoad();
    return OS.ok ? NULL : OS.err;
} /* 오류 메시지 (없으면 NULL) */

/* 연결 하나 (평문이면 ssl = NULL) */
typedef struct {
    int fd;
    void *ssl;
    pthread_mutex_t mu;
} Ts;

static void tsBlock(int fd, int nb) {
    int f = fcntl(fd, F_GETFL, 0);
    if (f >= 0) fcntl(fd, F_SETFL, nb ? f | O_NONBLOCK : f & ~O_NONBLOCK);
}

static int tsRcvTimeo(int fd) { /* 소켓의 SO_RCVTIMEO (ms · 없으면 -1 = 끝없이) — 평문일 때와 같은 기다림 */
    struct timeval t;
    socklen_t l = sizeof t;
    if (getsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, &l) || (!t.tv_sec && !t.tv_usec)) return -1;
    return (int)(t.tv_sec * 1000 + t.tv_usec / 1000);
}

static int tsWait(int fd, int wr, int ms) {
    struct pollfd p = {fd, (short)(wr ? POLLOUT : POLLIN), 0};
    int r;
    do r = poll(&p, 1, ms);
    while (r < 0 && errno == EINTR);
    return r;
}

/* 악수가 끝난 Ts (실패하면 NULL · fd 는 닫지 않음) — host = 확인할 서버 이름 (클라이언트) · ctx = 서버의 SSL_CTX */
static void *CLICTX;

static Ts *tsConnect(int fd, const char *host) {
    if (!osslLoad()) return NULL;
    pthread_mutex_lock(&OSMU);
    if (!CLICTX && (CLICTX = OS.CTX_new(OS.TLS_client_method()))) {
        OS.CTX_set_default_verify_paths(CLICTX); /* 시스템 인증서 (SSL_CERT_FILE · SSL_CERT_DIR 로 바꿀 수 있음) */
        OS.CTX_set_verify(CLICTX, 1 /* SSL_VERIFY_PEER */, NULL);
        OS.CTX_ctrl(CLICTX, 123 /* SSL_CTRL_SET_MIN_PROTO_VERSION */, 0x0303 /* TLS 1.2 */, NULL);
    }
    void *ctx = CLICTX;
    pthread_mutex_unlock(&OSMU);
    if (!ctx) return NULL;
    void *s = OS.SSL_new(ctx);
    if (!s) return NULL;
    OS.set_fd(s, fd);
    OS.SSL_ctrl(s, 55 /* SSL_CTRL_SET_TLSEXT_HOSTNAME */, 0 /* host_name */, (void *)host); /* SNI */
    OS.set1_host(s, host); /* 인증서의 이름이 host 와 맞는지 */
    if (OS.SSL_connect(s) != 1 || OS.get_verify_result(s) != 0) {
        OS.ERR_clear();
        OS.SSL_free(s);
        return NULL;
    }
    Ts *t = calloc(1, sizeof *t);
    t->fd = fd;
    t->ssl = s;
    pthread_mutex_init(&t->mu, NULL);
    tsBlock(fd, 1);
    return t;
}

static Ts *tsAccept(int fd, void *ctx, int ms) {
    void *s = OS.SSL_new(ctx);
    if (!s) return NULL;
    OS.set_fd(s, fd);
    tsBlock(fd, 1);
    for (;;) { /* 악수도 마감 안에 (느리게 보내기 막음) */
        int r = OS.SSL_accept(s);
        if (r == 1) break;
        int e = OS.get_error(s, r);
        if ((e == 2 /* WANT_READ */ || e == 3 /* WANT_WRITE */) && tsWait(fd, e == 3, ms) > 0) continue;
        OS.ERR_clear();
        OS.SSL_free(s);
        tsBlock(fd, 0);
        return NULL;
    }
    Ts *t = calloc(1, sizeof *t);
    t->fd = fd;
    t->ssl = s;
    pthread_mutex_init(&t->mu, NULL);
    return t;
}

/* 평문을 n 바이트까지 · 0 = 닫힘 · -1 = 오류 (기다림이 지나면 errno = EAGAIN) */
static int tsRead(Ts *t, void *out, int n) {
    int ms = tsRcvTimeo(t->fd);
    for (;;) {
        pthread_mutex_lock(&t->mu);
        int k = OS.SSL_read(t->ssl, out, n), e = k > 0 ? 0 : OS.get_error(t->ssl, k);
        if (e && e != 2 && e != 3) OS.ERR_clear();
        pthread_mutex_unlock(&t->mu);
        if (k > 0) return k;
        if (e == 2 || e == 3) {
            int w = tsWait(t->fd, e == 3, ms);
            if (w > 0) continue;
            if (w == 0) errno = EAGAIN;
            return -1;
        }
        return e == 6 /* ZERO_RETURN */ || e == 5 /* SYSCALL (끊김) */ ? 0 : -1;
    }
}

static int tsWrite(Ts *t, const void *d, size_t n) {
    const char *p = d;
    int ok = 1;
    pthread_mutex_lock(&t->mu);
    while (ok && n) {
        int k = OS.SSL_write(t->ssl, p, (int)(n > (1u << 30) ? (1u << 30) : n));
        if (k > 0) {
            p += k;
            n -= (size_t)k;
            continue;
        }
        int e = OS.get_error(t->ssl, k);
        /* 받지 않는 쪽이면 보내기 한도에서 실패 */
        if (e == 2 || e == 3) {
            if (tsWait(t->fd, e == 3, SRV_SNDTIMEO) > 0) continue;
        }
        OS.ERR_clear();
        ok = 0;
    }
    pthread_mutex_unlock(&t->mu);
    return ok;
}

static void tsEnd(Ts *t) { /* close_notify 를 보내고 정리 (fd 는 닫지 않음) */
    if (!t) return;
    pthread_mutex_lock(&t->mu);
    OS.SSL_shutdown(t->ssl);
    OS.ERR_clear();
    OS.SSL_free(t->ssl);
    pthread_mutex_unlock(&t->mu);
    pthread_mutex_destroy(&t->mu);
    free(t);
}

/* 서버 인증서: .pfx (PKCS#12 · 인증서 + 개인 키 + 중간 인증서) → SSL_CTX */
static void *tsServerCtx(const unsigned char *pfx, size_t n, const char *pw) {
    if (!osslLoad()) return NULL;
    const unsigned char *p = pfx;
    void *p12 = OS.d2i_PKCS12(NULL, &p, (long)n);
    if (!p12) {
        OS.ERR_clear();
        return NULL;
    }
    void *key = NULL, *cert = NULL, *ca = NULL;
    int ok = OS.PKCS12_parse(p12, pw ? pw : "", &key, &cert, &ca) == 1 && key && cert;
    OS.PKCS12_free(p12);
    void *ctx = ok ? OS.CTX_new(OS.TLS_server_method()) : NULL;
    if (ctx) {
        OS.CTX_ctrl(ctx, 123, 0x0303, NULL);
        ok = OS.CTX_use_certificate(ctx, cert) == 1 && OS.CTX_use_PrivateKey(ctx, key) == 1 &&
             OS.CTX_check_private_key(ctx) == 1;
        /* 넘긴 중간 인증서는 ctx 가 가짐 */
        if (ok && ca)
            for (int i = 0; i < OS.sk_num(ca); i++) {
                void *x = OS.sk_value(ca, i);
                if (OS.CTX_ctrl(ctx, 14 /* SSL_CTRL_EXTRA_CHAIN_CERT */, 0, x) != 1) OS.X509_free(x);
            }
        else if (ca)
            for (int i = 0; i < OS.sk_num(ca); i++) OS.X509_free(OS.sk_value(ca, i));
        if (!ok) {
            OS.CTX_free(ctx);
            ctx = NULL;
        }
    } else if (ca)
        for (int i = 0; i < OS.sk_num(ca); i++) OS.X509_free(OS.sk_value(ca, i));
    if (ca) OS.sk_free(ca);
    if (cert) OS.X509_free(cert);
    if (key) OS.EVP_PKEY_free(key);
    OS.ERR_clear();
    return ctx;
}

/* PEM — cert = 서버 인증서 다음에 중간 인증서들 (Let's Encrypt 의 fullchain.pem) · key = 개인 키 (PKCS#8 · RSA · EC ·
 * 암호 없음) */
static void *tsServerCtxPem(const unsigned char *cert, size_t cn, const unsigned char *key, size_t kn) {
    if (!osslLoad() || cn > 0x7fffffff || kn > 0x7fffffff) return NULL;
    void *bc = OS.BIO_new_mem_buf(cert, (int)cn), *bk = OS.BIO_new_mem_buf(key, (int)kn);
    void *leaf = bc ? OS.PEM_read_bio_X509(bc, NULL, NULL, NULL) : NULL,
         *pk = bk ? OS.PEM_read_bio_PrivateKey(bk, NULL, NULL, (void *)"") : NULL;
    void *ctx = leaf && pk ? OS.CTX_new(OS.TLS_server_method()) : NULL;
    if (ctx) {
        OS.CTX_ctrl(ctx, 123, 0x0303, NULL);
        int ok = OS.CTX_use_certificate(ctx, leaf) == 1 && OS.CTX_use_PrivateKey(ctx, pk) == 1 &&
                 OS.CTX_check_private_key(ctx) == 1;
        /* 넘긴 중간 인증서는 ctx 가 가짐 */
        for (void *x; ok && (x = OS.PEM_read_bio_X509(bc, NULL, NULL, NULL));)
            if (OS.CTX_ctrl(ctx, 14 /* SSL_CTRL_EXTRA_CHAIN_CERT */, 0, x) != 1) {
                OS.X509_free(x);
                ok = 0;
            }
        if (!ok) {
            OS.CTX_free(ctx);
            ctx = NULL;
        }
    }
    if (leaf) OS.X509_free(leaf);
    if (pk) OS.EVP_PKEY_free(pk);
    if (bc) OS.BIO_free(bc);
    if (bk) OS.BIO_free(bk);
    OS.ERR_clear(); /* 체인 끝의 "더 없음" 오류 */
    return ctx;
}
