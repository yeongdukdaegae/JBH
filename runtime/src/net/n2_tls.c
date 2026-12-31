/* n2_tls.c — 소켓 · TLS
 * net.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static pthread_cond_t CV = PTHREAD_COND_INITIALIZER;
static unsigned SEQ;

static int skSend(sk_t s, const void *b, size_t n) {
    const char *p = b;
    while (n) {
        int k = send(s, p, (int)(n > (1u << 30) ? (1u << 30) : n), SK_NOSIG);
        if (k <= 0) return 0;
        p += k;
        n -= (size_t)k;
    }
    return 1;
}
/* ---- 연결 하나의 입출력: 평문 소켓 또는 TLS (https · wss — Windows 의 SChannel) ---- */
typedef struct TCred TCred;
typedef struct Tls Tls;

/* pre: 먼저 내줄 바이트 (WebSocket 악수와 같이 온 첫 틀) */
typedef struct {
    sk_t s;
    Tls *t;
    const unsigned char *pre;
    int pn;
} Io;
#ifdef _WIN32
/* 서버의 인증서 (.pfx 를 읽은 것) — 그 서버와 연결들이 나눠 씀 (ref) */
struct TCred {
    CredHandle h;
    HCERTSTORE st;
    PCCERT_CONTEXT cert;
    int ref;
};

/* e = 받은 암호문 (en 바이트) · p = 풀어 둔 평문 (poff 부터 pn 까지) */
struct Tls {
    CtxtHandle ctx;
    TCred *cr;
    SecPkgContext_StreamSizes sz;
    unsigned char *e, *p;
    int en, ecap, pn, poff, pcap;
};

#define TLS_ASC \
    (ASC_REQ_SEQUENCE_DETECT | ASC_REQ_REPLAY_DETECT | ASC_REQ_CONFIDENTIALITY | ASC_REQ_EXTENDED_ERROR | \
     ASC_REQ_ALLOCATE_MEMORY | ASC_REQ_STREAM)

/* .pfx 를 가져올 때 개인 키가 이 사용자의 키 저장소에 들어감 (SChannel 이 쓰려면 저장해야 함) — 서버를 닫을 때 지움 */
static void credKeyDelete(PCCERT_CONTEXT c) {
    DWORD n = 0;
    if (!CertGetCertificateContextProperty(c, CERT_KEY_PROV_INFO_PROP_ID, NULL, &n) || !n) return;
    CRYPT_KEY_PROV_INFO *ki = malloc(n);
    if (CertGetCertificateContextProperty(c, CERT_KEY_PROV_INFO_PROP_ID, ki, &n)) {
        if (ki->dwProvType == 0) { /* CNG */
            NCRYPT_PROV_HANDLE pv;
            NCRYPT_KEY_HANDLE k;
            if (NCryptOpenStorageProvider(&pv, ki->pwszProvName, 0) == 0) {
                if (NCryptOpenKey(pv, &k, ki->pwszContainerName, 0, ki->dwFlags & NCRYPT_MACHINE_KEY_FLAG) == 0)
                    NCryptDeleteKey(k, 0);
                NCryptFreeObject(pv);
            }
        } else {
            HCRYPTPROV h;
            CryptAcquireContextW(&h, ki->pwszContainerName, ki->pwszProvName, ki->dwProvType,
                                 CRYPT_DELETEKEYSET | (ki->dwFlags & CRYPT_MACHINE_KEYSET));
        }
    }
    free(ki);
}

/* 인증서를 읽지 못한 까닭 (마지막 것 · 오류 메시지에 붙임) */
static char TLS_WHY[200];

static void tlsWhy(const char *step, long code) {
    snprintf(TLS_WHY, sizeof TLS_WHY, code ? "%s (0x%08lx)" : "%s", step, (unsigned long)code);
}

const char *jdh_tls_why(void) { return TLS_WHY[0] ? TLS_WHY : NULL; }

static TCred *credFromStore(HCERTSTORE st);

static TCred *credNew(const unsigned char *pfx, size_t n, const char *pw) {
    wchar_t wp[512];
    if (!MultiByteToWideChar(CP_UTF8, 0, pw ? pw : "", -1, wp, 512)) return NULL;
    CRYPT_DATA_BLOB b = {(DWORD)n, (BYTE *)pfx};
    if (!PFXIsPFXBlob(&b)) return NULL;
    HCERTSTORE st = PFXImportCertStore(&b, wp, CRYPT_USER_KEYSET);
    SecureZeroMemory(wp, sizeof wp);
    if (!st) return NULL;
    return credFromStore(st);
}

/* SChannel 자격 증명 (st 안에서 개인 키가 붙은 인증서) — 없으면 st 의 키를 지우고 st 를 닫음 */
static TCred *credFromStore(HCERTSTORE st) {
    PCCERT_CONTEXT c = NULL;
    TCred *r = NULL;
    while (!r && (c = CertEnumCertificatesInStore(st, c))) { /* 개인 키가 있는 인증서 (자격 증명을 얻을 수 있는 것) */
        SCHANNEL_CRED sc;
        memset(&sc, 0, sizeof sc);
        sc.dwVersion = SCHANNEL_CRED_VERSION;
        sc.cCreds = 1;
        sc.paCred = &c;
        sc.dwFlags = SCH_USE_STRONG_CRYPTO;
        CredHandle h;
        TimeStamp ts;
        SECURITY_STATUS e =
            AcquireCredentialsHandleW(NULL, (LPWSTR)UNISP_NAME_W, SECPKG_CRED_INBOUND, NULL, &sc, NULL, NULL, &h, &ts);
        if (e == SEC_E_OK) {
            r = calloc(1, sizeof *r);
            r->h = h;
            r->st = st;
            r->cert = CertDuplicateCertificateContext(c);
            r->ref = 1;
        } else tlsWhy("SChannel 이 인증서와 키를 받지 않음", (long)e);
    }
    if (c) CertFreeCertificateContext(c);
    if (!r) {
        for (PCCERT_CONTEXT q = NULL; (q = CertEnumCertificatesInStore(st, q));) credKeyDelete(q);
        CertCloseStore(st, 0);
    }
    return r;
}

/* PEM 의 "-----BEGIN <tag>-----" 덩어리를 차례로 (DER · 없으면 NULL) — *at 부터 찾고 다음 자리로 옮김 */
static unsigned char *pemNext(const char *t, size_t n, size_t *at, const char *tag, DWORD *outn) {
    char beg[64];
    int bl = snprintf(beg, sizeof beg, "-----BEGIN %s-----", tag);
    for (size_t i = *at; i + (size_t)bl <= n; i++) {
        if (memcmp(t + i, beg, (size_t)bl)) continue;
        char end[64];
        int el = snprintf(end, sizeof end, "-----END %s-----", tag);
        size_t j = i + (size_t)bl;
        while (j + (size_t)el <= n && memcmp(t + j, end, (size_t)el)) j++;
        if (j + (size_t)el > n) return NULL;
        *at = j + (size_t)el;
        DWORD dn = 0;
        if (!CryptStringToBinaryA(t + i + bl, (DWORD)(j - i - (size_t)bl), CRYPT_STRING_BASE64, NULL, &dn, NULL,
                                  NULL) ||
            !dn)
            return NULL;
        unsigned char *d = malloc(dn);
        if (!CryptStringToBinaryA(t + i + bl, (DWORD)(j - i - (size_t)bl), CRYPT_STRING_BASE64, d, &dn, NULL, NULL)) {
            free(d);
            return NULL;
        }
        *outn = dn;
        return d;
    }
    return NULL;
}

static size_t derLen(unsigned char *o, size_t n) { /* DER 길이 바이트 (o 가 NULL 이면 길이만) */
    if (n < 128) {
        if (o) o[0] = (unsigned char)n;
        return 1;
    }
    int k = n > 0xffffff ? 4 : n > 0xffff ? 3 : n > 0xff ? 2 : 1;
    if (o) {
        o[0] = (unsigned char)(0x80 | k);
        for (int i = 0; i < k; i++) o[1 + i] = (unsigned char)(n >> (8 * (k - 1 - i)));
    }
    return (size_t)k + 1;
}

/* RSA PRIVATE KEY (PKCS#1) → PKCS#8 (PrivateKeyInfo: 판 0 · rsaEncryption · 키) */
static unsigned char *pkcs1to8(const unsigned char *k, DWORD kn, DWORD *outn) {
    static const unsigned char head[] = {0x02, 0x01, 0x00, 0x30, 0x0d, 0x06, 0x09, 0x2a, 0x86,
                                         0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x01, 0x05, 0x00};
    size_t os = 1 + derLen(NULL, kn) + kn, body = sizeof head + os, tot = 1 + derLen(NULL, body) + body;
    unsigned char *o = malloc(tot), *p = o;
    *p++ = 0x30;
    p += derLen(p, body);
    memcpy(p, head, sizeof head);
    p += sizeof head;
    *p++ = 0x04;
    p += derLen(p, kn);
    memcpy(p, k, kn);
    *outn = (DWORD)tot;
    return o;
}

/* 개인 키가 인증서의 공개 키와 짝인지 (SChannel 은 자격 증명을 만들 때 보지 않음 — 다시 읽을 때 틀린 짝으로 바꾸지
 * 않게) · 모르는 알고리즘은 1 */
static int keyMatches(NCRYPT_KEY_HANDLE hk, PCCERT_CONTEXT leaf) {
    CERT_PUBLIC_KEY_INFO *pi = &leaf->pCertInfo->SubjectPublicKeyInfo;
    DWORD xn = 0;
    int ok = 0;
    if (NCryptExportKey(hk, 0, BCRYPT_PUBLIC_KEY_BLOB, NULL, NULL, 0, &xn, 0) != 0 || xn < 8) return 0;
    unsigned char *x = malloc(xn);
    if (NCryptExportKey(hk, 0, BCRYPT_PUBLIC_KEY_BLOB, NULL, x, xn, &xn, 0) != 0) {
        free(x);
        return 0;
    }
    if (!strcmp(pi->Algorithm.pszObjId, szOID_RSA_RSA)) { /* BCRYPT_RSAKEY_BLOB — 맨 앞 Magic 만 빼고 같아야 함 */
        BYTE *y = NULL;
        DWORD yn = 0;
        if (CryptDecodeObjectEx(X509_ASN_ENCODING, CNG_RSA_PUBLIC_KEY_BLOB, pi->PublicKey.pbData, pi->PublicKey.cbData,
                                CRYPT_DECODE_ALLOC_FLAG, NULL, &y, &yn)) {
            ok = yn == xn && !memcmp(x + 4, y + 4, xn - 4);
            LocalFree(y);
        }
        /* 인증서 = 04 · X · Y · BCRYPT_ECCKEY_BLOB = Magic · cbKey · X · Y */
    } else if (!strcmp(pi->Algorithm.pszObjId, szOID_ECC_PUBLIC_KEY)) {
        DWORD cb = *(DWORD *)(x + 4);
        const BYTE *q = pi->PublicKey.pbData;
        ok = pi->PublicKey.cbData == 1 + 2 * cb && q[0] == 4 && xn >= 8 + 2 * cb && !memcmp(q + 1, x + 8, 2 * cb);
    } else ok = 1;
    free(x);
    return ok;
}

/* PEM 인증서 (fullchain) + 개인 키 → SChannel — 키는 CNG 저장소에 이름을 붙여 넣음 (SChannel 이 쓰려면 저장해야 함 ·
 * 서버를 닫을 때 지움) */
static TCred *credPem(const unsigned char *cert, size_t cn, const unsigned char *key, size_t kn) {
    if (cn > 0x7fffffff || kn > 0x7fffffff) return NULL;
    HCERTSTORE st = CertOpenStore(CERT_STORE_PROV_MEMORY, 0, 0, CERT_STORE_CREATE_NEW_FLAG, NULL);
    if (!st) return NULL;
    PCCERT_CONTEXT leaf = NULL;
    size_t at = 0;
    DWORD dn;
    unsigned char *d;
    /* 첫 것 = 서버 인증서 · 나머지 = 중간 인증서 (체인을 보낼 때 씀) */
    while ((d = pemNext((const char *)cert, cn, &at, "CERTIFICATE", &dn))) {
        PCCERT_CONTEXT x = NULL;
        CertAddEncodedCertificateToStore(st, X509_ASN_ENCODING, d, dn, CERT_STORE_ADD_ALWAYS, leaf ? NULL : &x);
        free(d);
        if (!leaf) {
            if (!x) {
                tlsWhy("인증서 PEM 을 읽지 못함", (long)GetLastError());
                break;
            }
            leaf = x;
        }
    }
    if (!leaf && !TLS_WHY[0]) tlsWhy("인증서 파일에 -----BEGIN CERTIFICATE----- 가 없음", 0);
    at = 0;
    DWORD p8n = 0;
    unsigned char *p8 = pemNext((const char *)key, kn, &at, "PRIVATE KEY", &p8n);
    if (!p8) {
        at = 0;
        unsigned char *p1 = pemNext((const char *)key, kn, &at, "RSA PRIVATE KEY", &dn);
        if (p1) {
            p8 = pkcs1to8(p1, dn, &p8n);
            SecureZeroMemory(p1, dn);
            free(p1);
        }
    }
    TCred *r = NULL;
    if (leaf && !p8) tlsWhy("개인 키 파일에 -----BEGIN PRIVATE KEY----- (PKCS#8) · RSA PRIVATE KEY 가 없음", 0);
    if (leaf && p8) {
        static volatile LONG seq;
        wchar_t name[96];
        swprintf(name, 96, L"JawBreaker-%lu-%ld-%llu", (unsigned long)GetCurrentProcessId(), InterlockedIncrement(&seq),
                 (unsigned long long)GetTickCount64());
        NCRYPT_PROV_HANDLE pv = 0;
        NCRYPT_KEY_HANDLE hk = 0;
        int ok = 0;
        SECURITY_STATUS e = NCryptOpenStorageProvider(&pv, MS_KEY_STORAGE_PROVIDER, 0);
        if (e) tlsWhy("키 저장소 (CNG) 를 열지 못함", (long)e);
        else {
            NCryptBuffer nb = {(ULONG)((wcslen(name) + 1) * sizeof(wchar_t)), NCRYPTBUFFER_PKCS_KEY_NAME, name};
            NCryptBufferDesc bd = {NCRYPTBUFFER_VERSION, 1, &nb};
            e = NCryptImportKey(pv, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, &bd, &hk, p8, p8n,
                                NCRYPT_OVERWRITE_KEY_FLAG | NCRYPT_DO_NOT_FINALIZE_FLAG);
            if (e) tlsWhy("개인 키를 가져오지 못함", (long)e);
            else {
                if ((e = NCryptFinalizeKey(hk, 0))) tlsWhy("개인 키를 저장하지 못함", (long)e);
                else if (!keyMatches(hk, leaf)) tlsWhy("개인 키가 인증서와 짝이 맞지 않음", 0);
                else ok = 1;
                if (!ok) NCryptDeleteKey(hk, 0);
                else NCryptFreeObject(hk);
            }
            NCryptFreeObject(pv);
        }
        if (ok) {
            /* CNG 키: 형식 0 · 키 종류 0 (CERT_NCRYPT_KEY_SPEC 는 키를 얻을 때 돌려받는 값 · 여기 넣으면 SChannel 이
             * SEC_E_UNKNOWN_CREDENTIALS) */
            CRYPT_KEY_PROV_INFO ki;
            memset(&ki, 0, sizeof ki);
            ki.pwszContainerName = name;
            ki.pwszProvName = (LPWSTR)MS_KEY_STORAGE_PROVIDER;
            ki.dwProvType = 0;
            ki.dwKeySpec = 0;
            if (CertSetCertificateContextProperty(leaf, CERT_KEY_PROV_INFO_PROP_ID, 0, &ki)) {
                CertFreeCertificateContext(leaf);
                leaf = NULL;
                r = credFromStore(st);
                st = NULL;
            } else {
                tlsWhy("인증서에 키를 붙이지 못함", (long)GetLastError());
                credKeyDelete(leaf);
            }
        }
    }
    if (p8) {
        SecureZeroMemory(p8, p8n);
        free(p8);
    }
    if (leaf) CertFreeCertificateContext(leaf);
    if (st) CertCloseStore(st, 0);
    return r;
}

static void credDrop(TCred *r) { /* MU 를 잡은 채로 */
    if (!r || --r->ref > 0) return;
    FreeCredentialsHandle(&r->h);
    for (PCCERT_CONTEXT q = NULL; (q = CertEnumCertificatesInStore(r->st, q));) credKeyDelete(q);
    CertFreeCertificateContext(r->cert);
    CertCloseStore(r->st, 0);
    free(r);
}

static Tls *tlsAccept(sk_t s, TCred *cr) {
    Tls *t = calloc(1, sizeof *t);
    t->cr = cr;
    t->ecap = 1 << 17;
    t->e = malloc((size_t)t->ecap);
    int first = 1, need = 1;
    for (;;) {
        if (need) {
            if (t->en >= t->ecap) break;
            int k = recv(s, (char *)t->e + t->en, t->ecap - t->en, 0);
            if (k <= 0) break;
            t->en += k;
        }
        SecBuffer ib[2] = {{(ULONG)t->en, SECBUFFER_TOKEN, t->e}, {0, SECBUFFER_EMPTY, NULL}};
        SecBuffer ob[2] = {{0, SECBUFFER_TOKEN, NULL}, {0, SECBUFFER_ALERT, NULL}};
        SecBufferDesc id = {SECBUFFER_VERSION, 2, ib}, od = {SECBUFFER_VERSION, 2, ob};
        ULONG of = 0;
        TimeStamp ts;
        SECURITY_STATUS r =
            AcceptSecurityContext(&cr->h, first ? NULL : &t->ctx, &id, TLS_ASC, 0, &t->ctx, &od, &of, &ts);
        if (r == SEC_E_INCOMPLETE_MESSAGE) {
            need = 1;
            continue;
        }
        if (r == SEC_E_OK || r == SEC_I_CONTINUE_NEEDED) first = 0;
        int sent = 1;
        if (ob[0].cbBuffer && ob[0].pvBuffer) sent = skSend(s, ob[0].pvBuffer, ob[0].cbBuffer);
        if (ob[0].pvBuffer) FreeContextBuffer(ob[0].pvBuffer);
        if (ob[1].pvBuffer) FreeContextBuffer(ob[1].pvBuffer);
        if (!sent || (r != SEC_E_OK && r != SEC_I_CONTINUE_NEEDED)) break;
        if (ib[1].BufferType == SECBUFFER_EXTRA && ib[1].cbBuffer) {
            memmove(t->e, t->e + t->en - ib[1].cbBuffer, ib[1].cbBuffer);
            t->en = (int)ib[1].cbBuffer;
            need = 0;
        } else {
            t->en = 0;
            need = 1;
        }
        if (r == SEC_E_OK) {
            if (QueryContextAttributesW(&t->ctx, SECPKG_ATTR_STREAM_SIZES, &t->sz) != SEC_E_OK) break;
            int want = (int)(t->sz.cbHeader + t->sz.cbMaximumMessage + t->sz.cbTrailer) + 1024;
            if (want > t->ecap) {
                t->ecap = want;
                t->e = realloc(t->e, (size_t)want);
            }
            return t;
        }
    }
    if (!first) DeleteSecurityContext(&t->ctx);
    free(t->e);
    free(t);
    return NULL;
}

static int tlsRecv(Io *io, void *out, int n) { /* 평문을 n 바이트까지 · 0 = 닫힘 · -1 = 오류 */
    Tls *t = io->t;
    for (;;) {
        if (t->pn > t->poff) {
            int k = t->pn - t->poff < n ? t->pn - t->poff : n;
            memcpy(out, t->p + t->poff, (size_t)k);
            t->poff += k;
            return k;
        }
        if (t->en) {
            SecBuffer b[4] = {{(ULONG)t->en, SECBUFFER_DATA, t->e},
                              {0, SECBUFFER_EMPTY, NULL},
                              {0, SECBUFFER_EMPTY, NULL},
                              {0, SECBUFFER_EMPTY, NULL}};
            SecBufferDesc d = {SECBUFFER_VERSION, 4, b};
            SECURITY_STATUS r = DecryptMessage(&t->ctx, &d, 0, NULL);
            if (r == SEC_E_OK) {
                int ext = 0;
                for (int i = 0; i < 4; i++) {
                    if (b[i].BufferType == SECBUFFER_DATA && b[i].cbBuffer) {
                        if ((int)b[i].cbBuffer > t->pcap) {
                            t->pcap = (int)b[i].cbBuffer;
                            t->p = realloc(t->p, (size_t)t->pcap);
                        }
                        memcpy(t->p, b[i].pvBuffer, b[i].cbBuffer);
                        t->pn = (int)b[i].cbBuffer;
                        t->poff = 0;
                    }
                    if (b[i].BufferType == SECBUFFER_EXTRA) ext = (int)b[i].cbBuffer;
                }
                if (ext) memmove(t->e, t->e + t->en - ext, (size_t)ext);
                t->en = ext;
                continue;
            }
            if (r == SEC_I_CONTEXT_EXPIRED) return 0;
            if (r != SEC_E_INCOMPLETE_MESSAGE) return -1; /* SEC_I_RENEGOTIATE 등은 받지 않음 */
        }
        if (t->en >= t->ecap) return -1;
        int k = recv(io->s, (char *)t->e + t->en, t->ecap - t->en, 0);
        if (k <= 0) return k < 0 ? -1 : 0;
        t->en += k;
    }
}

static int tlsSend(Io *io, const void *d, size_t n) {
    Tls *t = io->t;
    const unsigned char *p = d;
    unsigned char *buf = malloc(t->sz.cbHeader + t->sz.cbMaximumMessage + t->sz.cbTrailer);
    int ok = 1;
    while (ok && n) {
        ULONG k = n > t->sz.cbMaximumMessage ? t->sz.cbMaximumMessage : (ULONG)n;
        memcpy(buf + t->sz.cbHeader, p, k);
        SecBuffer b[4] = {{t->sz.cbHeader, SECBUFFER_STREAM_HEADER, buf},
                          {k, SECBUFFER_DATA, buf + t->sz.cbHeader},
                          {t->sz.cbTrailer, SECBUFFER_STREAM_TRAILER, buf + t->sz.cbHeader + k},
                          {0, SECBUFFER_EMPTY, NULL}};
        SecBufferDesc dd = {SECBUFFER_VERSION, 4, b};
        ok = EncryptMessage(&t->ctx, 0, &dd, 0) == SEC_E_OK &&
             skSend(io->s, buf, b[0].cbBuffer + b[1].cbBuffer + b[2].cbBuffer);
        p += k;
        n -= k;
    }
    free(buf);
    return ok;
}

static void tlsEnd(Io *io) { /* close_notify 를 보내고 정리 */
    Tls *t = io->t;
    if (!t) return;
    DWORD tok = SCHANNEL_SHUTDOWN;
    SecBuffer tb = {sizeof tok, SECBUFFER_TOKEN, &tok};
    SecBufferDesc td = {SECBUFFER_VERSION, 1, &tb};
    if (ApplyControlToken(&t->ctx, &td) == SEC_E_OK) {
        SecBuffer ob = {0, SECBUFFER_TOKEN, NULL};
        SecBufferDesc od = {SECBUFFER_VERSION, 1, &ob};
        ULONG of;
        TimeStamp ts;
        SECURITY_STATUS r = AcceptSecurityContext(&t->cr->h, &t->ctx, NULL, TLS_ASC, 0, NULL, &od, &of, &ts);
        if ((r == SEC_E_OK || r == SEC_I_CONTINUE_NEEDED) && ob.pvBuffer && ob.cbBuffer)
            skSend(io->s, ob.pvBuffer, ob.cbBuffer);
        if (ob.pvBuffer) FreeContextBuffer(ob.pvBuffer);
    }
    DeleteSecurityContext(&t->ctx);
    pthread_mutex_lock(&MU);
    credDrop(t->cr);
    pthread_mutex_unlock(&MU);
    free(t->e);
    free(t->p);
    free(t);
    io->t = NULL;
}
#else
/* 리눅스: OpenSSL (ossl.h) — TCred = .pfx 로 만든 SSL_CTX (서버와 연결들이 나눠 씀) · Tls = Ts */
struct TCred {
    void *ctx;
    int ref;
};

struct Tls {
    Ts t;
};

static char TLS_WHY[200];

static void tlsWhy(const char *step, long code) {
    snprintf(TLS_WHY, sizeof TLS_WHY, code ? "%s (0x%08lx)" : "%s", step, (unsigned long)code);
}

const char *jdh_tls_why(void) { return TLS_WHY[0] ? TLS_WHY : NULL; }

static TCred *credNew(const unsigned char *pfx, size_t n, const char *pw) {
    void *ctx = tsServerCtx(pfx, n, pw);
    if (!ctx) return NULL;
    TCred *r = calloc(1, sizeof *r);
    r->ctx = ctx;
    r->ref = 1;
    return r;
}

static TCred *credPem(const unsigned char *cert, size_t cn, const unsigned char *key, size_t kn) {
    void *ctx = tsServerCtxPem(cert, cn, key, kn);
    if (!ctx) {
        tlsWhy("OpenSSL 이 인증서 · 개인 키 PEM 을 받지 않음 (형식이 틀렸거나 짝이 맞지 않음)", 0);
        return NULL;
    }
    TCred *r = calloc(1, sizeof *r);
    r->ctx = ctx;
    r->ref = 1;
    return r;
}

static void credDrop(TCred *r) {
    if (!r || --r->ref > 0) return;
    OS.CTX_free(r->ctx);
    free(r);
} /* MU 를 잡은 채로 */

/* Ts 를 Tls 로 (첫 자리가 같음) · 연결 (SSL) 이 SSL_CTX 를 따로 붙잡으므로 이 연결 몫의 cr 은 바로 놓음 */
static Tls *tlsAccept(sk_t s, TCred *cr) {
    Tls *t = (Tls *)tsAccept(s, cr->ctx, SRV_DEADLINE * 1000);
    if (t) {
        pthread_mutex_lock(&MU);
        credDrop(cr);
        pthread_mutex_unlock(&MU);
    }
    return t;
}

static int tlsRecv(Io *io, void *out, int n) { return tsRead(&io->t->t, out, n); }

static int tlsSend(Io *io, const void *d, size_t n) { return tsWrite(&io->t->t, d, n); }

static void tlsEnd(Io *io) {
    if (io->t) {
        tsEnd(&io->t->t);
        io->t = NULL;
    }
}
#endif
static int ioRecv(Io *io, void *b, int n) {
    if (io->pn > 0) {
        int k = io->pn < n ? io->pn : n;
        memcpy(b, io->pre, (size_t)k);
        io->pre += k;
        io->pn -= k;
        return k;
    }
    return io->t ? tlsRecv(io, b, n) : recv(io->s, b, n, 0);
}

static int ioRecvN(Io *io, void *b, size_t n) {
    char *p = b;
    while (n) {
        int k = ioRecv(io, p, (int)(n > (1u << 30) ? (1u << 30) : n));
        if (k <= 0) return 0;
        p += k;
        n -= (size_t)k;
    }
    return 1;
}

static int ioSend(Io *io, const void *b, size_t n) { return io->t ? tlsSend(io, b, n) : skSend(io->s, b, n); }

static void ioClose(Io *io) {
    tlsEnd(io);
    shutdown(io->s, 2);
    skClose(io->s);
}

static int lowEq(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return 0;
    }
    return 1;
}

/* "이름: 값\n…" 에서 이름의 값 (대소문자 무시 · 앞뒤 빈칸 뺌) → out */
static int hdrGet(const char *h, const char *name, char *out, size_t n) {
    size_t L = strlen(name);
    for (const char *p = h; p && *p;) {
        const char *e = strchr(p, '\n');
        size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln > L && p[L] == ':' && lowEq(p, name, L)) {
            const char *v = p + L + 1;
            while (*v == ' ' || *v == '\t') v++;
            size_t vl = (size_t)(p + ln - v);
            while (vl && (v[vl - 1] == ' ' || v[vl - 1] == '\t')) vl--;
            if (vl >= n) vl = n - 1;
            memcpy(out, v, vl);
            out[vl] = 0;
            return 1;
        }
        p = e ? e + 1 : NULL;
    }
    return 0;
}

/* SHA-1 · base64 (WebSocket 악수의 Sec-WebSocket-Accept) */
static void sha1(const unsigned char *m, size_t n, unsigned char out[20]) {
    unsigned h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    size_t tot = ((n + 8) / 64 + 1) * 64;
    unsigned char *b = calloc(1, tot);
    memcpy(b, m, n);
    b[n] = 0x80;
    unsigned long long bits = (unsigned long long)n * 8;
    for (int i = 0; i < 8; i++) b[tot - 1 - i] = (unsigned char)(bits >> (8 * i));
    for (size_t o = 0; o < tot; o += 64) {
        unsigned w[80];
        for (int i = 0; i < 16; i++)
            w[i] = (unsigned)b[o + 4 * i] << 24 | (unsigned)b[o + 4 * i + 1] << 16 | (unsigned)b[o + 4 * i + 2] << 8 |
                   b[o + 4 * i + 3];
        for (int i = 16; i < 80; i++) {
            unsigned x = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
            w[i] = x << 1 | x >> 31;
        }
        unsigned a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            unsigned f, k;
            if (i < 20) {
                f = (bb & c) | (~bb & d);
                k = 0x5A827999;
            } else if (i < 40) {
                f = bb ^ c ^ d;
                k = 0x6ED9EBA1;
            } else if (i < 60) {
                f = (bb & c) | (bb & d) | (c & d);
                k = 0x8F1BBCDC;
            } else {
                f = bb ^ c ^ d;
                k = 0xCA62C1D6;
            }
            unsigned t = (a << 5 | a >> 27) + f + e + k + w[i];
            e = d;
            d = c;
            c = bb << 30 | bb >> 2;
            bb = a;
            a = t;
        }
        h[0] += a;
        h[1] += bb;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    }
    free(b);
    for (int i = 0; i < 5; i++) {
        out[4 * i] = (unsigned char)(h[i] >> 24);
        out[4 * i + 1] = (unsigned char)(h[i] >> 16);
        out[4 * i + 2] = (unsigned char)(h[i] >> 8);
        out[4 * i + 3] = (unsigned char)h[i];
    }
}
