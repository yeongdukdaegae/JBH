/* j13_crypto.c — AAB manifest · zip · DER · RSA
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ----- AAB (Google Play 에 올리는 꼴) — 같은 manifest 를 protobuf (aapt2 의 Resources.proto) 로 · 리소스 표 ·
 * BundleConfig ----- */
static void pbVar(Bb *o, uint64_t v) {
    do {
        bbU8(o, (unsigned)(v & 127) | (v > 127 ? 128u : 0u));
        v >>= 7;
    } while (v);
}

static void pbInt(Bb *o, int f, uint64_t v) {
    pbVar(o, (uint64_t)f << 3);
    pbVar(o, v);
}

static void pbRaw(Bb *o, int f, const void *p, size_t n) {
    pbVar(o, (uint64_t)f << 3 | 2);
    pbVar(o, n);
    bbPut(o, p, n);
}

static void pbStr(Bb *o, int f, const char *t) { pbRaw(o, f, t, strlen(t)); }

static void pbMsg(Bb *o, int f, Bb *m) {
    pbRaw(o, f, m->b ? (const void *)m->b : "", m->n);
    free(m->b);
    memset(m, 0, sizeof *m);
}

static void axProto(Bb *o, const AxEl *e, int root) { /* XmlNode { element = 1 } */
    Bb el = {0};
    if (root) {
        Bb ns = {0};
        pbStr(&ns, 1, "android");
        pbStr(&ns, 2, AX_NS);
        pbMsg(&el, 1, &ns);
    }
    pbStr(&el, 3, e->name);
    for (int i = 0; i < e->nat; i++) {
        const AxAttr *a = &e->at[i];
        Bb at = {0}, item = {0}, v = {0};
        char t[48] = "";
        if (a->ns) pbStr(&at, 1, AX_NS);
        pbStr(&at, 2, a->name);
        if (a->type == 1) {
            const char *rn = a->v >> 24 == 1 ? "android:style/Theme.NoTitleBar.Fullscreen" : "drawable/icon";
            snprintf(t, sizeof t, "@%s", rn);
            pbInt(&v, 2, a->v);
            pbStr(&v, 3, rn);
            pbMsg(&item, 1, &v);
        } else if (a->type == 0x12) {
            snprintf(t, sizeof t, a->v ? "true" : "false");
            pbInt(&v, 8, a->v ? 1 : 0);
            pbMsg(&item, 7, &v);
        } else if (a->type == 0x11) {
            snprintf(t, sizeof t, "0x%x", a->v);
            pbInt(&v, 7, a->v);
            pbMsg(&item, 7, &v);
        } else if (a->type == 0x10) {
            snprintf(t, sizeof t, "%u", a->v);
            pbInt(&v, 6, a->v);
            pbMsg(&item, 7, &v);
        }
        pbStr(&at, 3, a->type == 3 ? a->s : t);
        if (a->id) pbInt(&at, 5, a->id);
        if (a->type != 3) pbMsg(&at, 6, &item);
        pbMsg(&el, 4, &at);
    }
    for (int k = 0; k < e->nkid; k++) {
        Bb kid = {0};
        axProto(&kid, e->kid[k], 0);
        pbMsg(&el, 5, &kid);
    }
    pbMsg(o, 1, &el);
}

static Bb aabResources(const char *pkg) { /* 리소스 하나: drawable/icon (0x7f010000) = res/drawable/icon.png */
    Bb o = {0}, pk = {0}, id = {0}, ty = {0}, en = {0}, cv = {0}, cfg = {0}, val = {0}, item = {0}, file = {0};
    pbStr(&file, 1, "res/drawable/icon.png");
    pbInt(&file, 2, 1);
    pbMsg(&item, 5, &file);
    pbMsg(&val, 4, &item);
    pbMsg(&cv, 1, &cfg);
    pbMsg(&cv, 2, &val);
    pbInt(&id, 1, 0);
    pbMsg(&en, 1, &id);
    pbStr(&en, 2, "icon");
    pbMsg(&en, 6, &cv);
    pbInt(&id, 1, 1);
    pbMsg(&ty, 1, &id);
    pbStr(&ty, 2, "drawable");
    pbMsg(&ty, 3, &en);
    pbInt(&id, 1, 0x7f);
    pbMsg(&pk, 1, &id);
    pbStr(&pk, 2, pkg);
    pbMsg(&pk, 3, &ty);
    pbMsg(&o, 2, &pk);
    return o;
}

/* 형식의 기준이 되는 bundletool 판 */
static Bb aabConfig(void) {
    Bb o = {0}, t = {0};
    pbStr(&t, 2, "1.18.3");
    pbMsg(&o, 1, &t);
    return o;
}

/* ----- zip (모두 압축 없이 · 4 바이트 정렬) ----- */
typedef struct {
    const char *name;
    const unsigned char *data;
    size_t n;
} ZEnt;

static void apkZip(ZEnt *e, int ne, Bb *body, Bb *cd, Bb *eocd) {
    for (int i = 0; i < ne; i++) {
        size_t nl = strlen(e[i].name);
        uint32_t crc = crc32b(e[i].data, e[i].n), off = (uint32_t)body->n;
        size_t pos = body->n + 30 + nl;
        unsigned extra = (unsigned)((4 - pos % 4) % 4);
        bbU32(body, 0x04034b50);
        bbU16(body, 20);
        bbU16(body, 0x0800);
        bbU16(body, 0);
        bbU16(body, 0);
        bbU16(body, 0x21);
        bbU32(body, crc);
        bbU32(body, (uint32_t)e[i].n);
        bbU32(body, (uint32_t)e[i].n);
        bbU16(body, (unsigned)nl);
        bbU16(body, extra);
        bbPut(body, e[i].name, nl);
        for (unsigned q = 0; q < extra; q++) bbU8(body, 0);
        bbPut(body, e[i].data, e[i].n);
        bbU32(cd, 0x02014b50);
        bbU16(cd, 20);
        bbU16(cd, 20);
        bbU16(cd, 0x0800);
        bbU16(cd, 0);
        bbU16(cd, 0);
        bbU16(cd, 0x21);
        bbU32(cd, crc);
        bbU32(cd, (uint32_t)e[i].n);
        bbU32(cd, (uint32_t)e[i].n);
        bbU16(cd, (unsigned)nl);
        bbU16(cd, 0);
        bbU16(cd, 0);
        bbU16(cd, 0);
        bbU16(cd, 0);
        bbU32(cd, 0);
        bbU32(cd, off);
        bbPut(cd, e[i].name, nl);
    }
    bbU32(eocd, 0x06054b50);
    bbU16(eocd, 0);
    bbU16(eocd, 0);
    bbU16(eocd, (unsigned)ne);
    bbU16(eocd, (unsigned)ne);
    bbU32(eocd, (uint32_t)cd->n);
    bbU32(eocd, (uint32_t)body->n);
    bbU16(eocd, 0);
}

/* ----- DER ----- */
static void derLen(Bb *o, size_t n) {
    if (n < 128) {
        bbU8(o, (unsigned)n);
        return;
    }
    unsigned char t[8];
    int k = 0;
    for (size_t x = n; x; x >>= 8) t[k++] = (unsigned char)x;
    bbU8(o, 0x80 | (unsigned)k);
    while (k) bbU8(o, t[--k]);
}

static Bb der(int tag, const Bb *c) {
    Bb o = {0};
    bbU8(&o, (unsigned)tag);
    derLen(&o, c->n);
    bbBb(&o, c);
    return o;
}

static Bb derRaw(int tag, const unsigned char *p, size_t n) {
    Bb c = {0};
    bbPut(&c, p, n);
    Bb o = der(tag, &c);
    free(c.b);
    return o;
}

static Bb derSeq(Bb *parts, int n) {
    Bb c = {0};
    for (int i = 0; i < n; i++) {
        bbBb(&c, &parts[i]);
        free(parts[i].b);
    }
    Bb o = der(0x30, &c);
    free(c.b);
    return o;
}

static Bb derOid(const char *s) {
    unsigned long p[16];
    int n = 0;
    for (const char *q = s; *q && n < 16;) {
        p[n++] = strtoul(q, (char **)&q, 10);
        if (*q == '.') q++;
    }
    Bb c = {0};
    bbU8(&c, (unsigned)(40 * p[0] + p[1]));
    for (int i = 2; i < n; i++) {
        unsigned char t[8];
        int k = 0;
        unsigned long v = p[i];
        t[k++] = v & 127;
        for (v >>= 7; v; v >>= 7) t[k++] = (unsigned char)((v & 127) | 128);
        while (k) bbU8(&c, t[--k]);
    }
    Bb o = der(0x06, &c);
    free(c.b);
    return o;
}

static Bb derInt(const unsigned char *be, size_t n) { /* 큰 수 (big-endian · 양수) */
    while (n > 1 && !be[0]) {
        be++;
        n--;
    }
    Bb c = {0};
    if (be[0] & 0x80) bbU8(&c, 0);
    bbPut(&c, be, n);
    Bb o = der(0x02, &c);
    free(c.b);
    return o;
}

/* 인증서 DER → SubjectPublicKeyInfo (tbs 의 7 번째 원소) */
static size_t derHdr(const unsigned char *u, size_t p, size_t *len) {
    size_t L = u[p + 1], h = 2;
    if (L & 0x80) {
        int k = (int)(L & 0x7f);
        L = 0;
        for (int i = 0; i < k; i++) L = L * 256 + u[p + 2 + i];
        h = 2 + (size_t)k;
    }
    *len = L;
    return h;
}

static int spkiOf(const unsigned char *cert, size_t cn, size_t *off, size_t *n) {
    size_t L, h = derHdr(cert, 0, &L);
    if (cert[0] != 0x30 || h + L > cn) return 0;
    size_t tl, th = derHdr(cert, h, &tl), p = h + th;
    for (int i = 0; i < 6; i++) {
        size_t l, hh = derHdr(cert, p, &l);
        p += hh + l;
        if (p >= cn) return 0;
    }
    size_t l, hh = derHdr(cert, p, &l);
    if (cert[p] != 0x30 || p + hh + l > cn) return 0;
    *off = p;
    *n = hh + l;
    return 1;
}

/* ----- RSA (서명 · 키 만들기) ----- */
#ifdef _WIN32
#include <ncrypt.h>
#ifndef NCRYPT_PKCS8_PRIVATE_KEY_BLOB
#define NCRYPT_PKCS8_PRIVATE_KEY_BLOB L"PKCS8_PRIVATEKEY"
#endif
static NCRYPT_KEY_HANDLE rsaImport(const unsigned char *p8, size_t n) {
    NCRYPT_PROV_HANDLE pv;
    NCRYPT_KEY_HANDLE k = 0;
    if (NCryptOpenStorageProvider(&pv, MS_KEY_STORAGE_PROVIDER, 0)) return 0;
    if (NCryptImportKey(pv, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, NULL, &k, (PBYTE)p8, (DWORD)n, 0)) {
        k = 0;
        if (!NCryptImportKey(pv, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, NULL, &k, (PBYTE)p8, (DWORD)n,
                             NCRYPT_DO_NOT_FINALIZE_FLAG)) {
            if (NCryptFinalizeKey(k, 0)) {
                NCryptFreeObject(k);
                k = 0;
            }
        } else k = 0;
    }
    NCryptFreeObject(pv);
    return k;
}

static Bb rsaSign(const unsigned char *p8, size_t p8n, const unsigned char *data, size_t n) {
    NCRYPT_KEY_HANDLE k = rsaImport(p8, p8n);
    if (!k) die("APK 서명 키를 읽지 못했습니다 (PKCS#8 RSA 가 아님)");
    unsigned char h[32];
    sha256raw(data, n, h);
    BCRYPT_PKCS1_PADDING_INFO pi = {BCRYPT_SHA256_ALGORITHM};
    unsigned char sig[1024];
    DWORD sl = 0;
    if (NCryptSignHash(k, &pi, h, 32, sig, sizeof sig, &sl, BCRYPT_PAD_PKCS1))
        die("APK 에 서명하지 못했습니다 (NCryptSignHash)");
    NCryptFreeObject(k);
    Bb o = {0};
    bbPut(&o, sig, sl);
    return o;
}

/* 새 RSA 2048 → PKCS#8 · SPKI */
static void rsaNew(Bb *p8, Bb *spki) {
    NCRYPT_PROV_HANDLE pv;
    NCRYPT_KEY_HANDLE k;
    if (NCryptOpenStorageProvider(&pv, MS_KEY_STORAGE_PROVIDER, 0) ||
        NCryptCreatePersistedKey(pv, &k, BCRYPT_RSA_ALGORITHM, NULL, 0, 0))
        die("서명 키를 만들지 못했습니다 (CNG)");
    DWORD len = 2048, pol = NCRYPT_ALLOW_EXPORT_FLAG | NCRYPT_ALLOW_PLAINTEXT_EXPORT_FLAG;
    NCryptSetProperty(k, NCRYPT_LENGTH_PROPERTY, (PBYTE)&len, sizeof len, 0);
    NCryptSetProperty(k, NCRYPT_EXPORT_POLICY_PROPERTY, (PBYTE)&pol, sizeof pol, 0);
    if (NCryptFinalizeKey(k, 0)) die("서명 키를 만들지 못했습니다 (CNG finalize)");
    DWORD n = 0;
    unsigned char *b;
    if (NCryptExportKey(k, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, NULL, NULL, 0, &n, 0))
        die("서명 키를 내보내지 못했습니다 (PKCS#8)");
    b = xalloc(n);
    NCryptExportKey(k, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, NULL, b, n, &n, 0);
    bbPut(p8, b, n);
    free(b);
    if (NCryptExportKey(k, 0, BCRYPT_RSAPUBLIC_BLOB, NULL, NULL, 0, &n, 0)) die("공개 키를 내보내지 못했습니다");
    b = xalloc(n);
    NCryptExportKey(k, 0, BCRYPT_RSAPUBLIC_BLOB, NULL, b, n, &n, 0);
    BCRYPT_RSAKEY_BLOB *kb = (BCRYPT_RSAKEY_BLOB *)b;
    unsigned char *e = b + sizeof *kb, *m = e + kb->cbPublicExp;
    Bb ints[2] = {derInt(m, kb->cbModulus), derInt(e, kb->cbPublicExp)};
    Bb rsapub = derSeq(ints, 2);
    Bb bit = {0};
    bbU8(&bit, 0);
    bbBb(&bit, &rsapub);
    Bb bits = der(0x03, &bit);
    Bb algp[2] = {derOid("1.2.840.113549.1.1.1"), derRaw(0x05, NULL, 0)};
    Bb alg = derSeq(algp, 2);
    Bb sp[2] = {alg, bits};
    Bb s = derSeq(sp, 2);
    bbBb(spki, &s);
    free(s.b);
    free(rsapub.b);
    free(bit.b);
    free(b);
    NCryptFreeObject(k);
    NCryptFreeObject(pv);
}
#else
static char *tmpPath(const char *tag) {
    const char *t = getenv("TMPDIR");
    return fmtdup("%s/jdh-apk-%d-%s", t && *t ? t : "/tmp", (int)getpid(), tag);
}

static Bb readBb(const char *p) {
    size_t n;
    unsigned char *b = readAll(p, &n);
    if (!b) die("읽지 못했습니다: %s", p);
    Bb o = {b, n, n};
    return o;
}

static Bb rsaSign(const unsigned char *p8, size_t p8n, const unsigned char *data, size_t n) {
    char *kp = tmpPath("key.der"), *dp = tmpPath("data"), *sp = tmpPath("sig");
    writeAll(kp, p8, p8n);
    writeAll(dp, data, n);
    char *cmd = fmtdup("openssl dgst -sha256 -keyform DER -sign '%s' -out '%s' '%s'", kp, sp, dp);
    if (run(cmd)) die("APK 에 서명하지 못했습니다 (openssl)");
    Bb o = readBb(sp);
    remove(kp);
    remove(dp);
    remove(sp);
    free(cmd);
    free(kp);
    free(dp);
    free(sp);
    return o;
}

static void rsaNew(Bb *p8, Bb *spki) {
    char *kp = tmpPath("new.der"), *pp = tmpPath("pub.der");
    /* PKCS#8 (웹 판의 키와 같은 꼴) */
    char *
        c1 = fmtdup(
           "openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 2>/dev/null | openssl pkcs8 -topk8 -nocrypt -outform DER -out '%s'",
           kp),
       *c2 = fmtdup("openssl pkey -inform DER -in '%s' -pubout -outform DER -out '%s'", kp, pp);
    if (run(c1) || run(c2)) die("서명 키를 만들지 못했습니다 (openssl)");
    Bb a = readBb(kp), b = readBb(pp);
    bbBb(p8, &a);
    bbBb(spki, &b);
    free(a.b);
    free(b.b);
    remove(kp);
    remove(pp);
    free(c1);
    free(c2);
    free(kp);
    free(pp);
}
#endif
/* 스스로 서명한 인증서 (웹 판 JBX.cert 와 같은 꼴: CN · 50 년 · sha256WithRSA) */
static Bb certMake(const Bb *p8, const Bb *spki, const char *cn) {
    Bb ap[2] = {derOid("1.2.840.113549.1.1.11"), derRaw(0x05, NULL, 0)};
    Bb alg = derSeq(ap, 2);
    Bb atv[2] = {derOid("2.5.4.3"), derRaw(0x0c, (const unsigned char *)cn, strlen(cn))};
    Bb atvs = derSeq(atv, 2);
    Bb rdn = der(0x31, &atvs);
    Bb nm[1] = {rdn};
    Bb name = derSeq(nm, 1);
    time_t now = time(NULL);
    struct tm g = *gmtime(&now);
    char t1[20], t2[20];
    strftime(t1, sizeof t1, "%Y%m%d%H%M%SZ", &g);
    g.tm_year += 50;
    strftime(t2, sizeof t2, "%Y%m%d%H%M%SZ", &g);
    Bb tv[2] = {derRaw(0x18, (const unsigned char *)t1, strlen(t1)),
                derRaw(0x18, (const unsigned char *)t2, strlen(t2))};
    Bb validity = derSeq(tv, 2);
    unsigned char ser[8];
    for (int i = 0; i < 8; i++) ser[i] = (unsigned char)(rand() ^ (int)(now >> (i * 3)));
    ser[0] = (ser[0] & 0x7f) | 1;
    unsigned char two = 2;
    Bb v = derRaw(0x02, &two, 1);
    Bb ver = der(0xa0, &v);
    free(v.b);
    Bb algCopy = {0};
    bbBb(&algCopy, &alg);
    Bb nameCopy = {0};
    bbBb(&nameCopy, &name);
    Bb sp = {0};
    bbBb(&sp, spki);
    Bb tp[7] = {ver, derRaw(0x02, ser, 8), algCopy, nameCopy, validity, name, sp};
    Bb tbs = derSeq(tp, 7);
    Bb sig = rsaSign(p8->b, p8->n, tbs.b, tbs.n);
    Bb sb = {0};
    bbU8(&sb, 0);
    bbBb(&sb, &sig);
    Bb sbits = der(0x03, &sb);
    free(sb.b);
    free(sig.b);
    Bb cp[3] = {tbs, alg, sbits};
    free(atvs.b);
    return derSeq(cp, 3);
}

/* JDH 설정 폴더: Windows = %APPDATA%\\JDH · 리눅스 = $XDG_CONFIG_HOME/jdh (없으면 ~/.config/jdh) */
static char *cfgDir(void) {
#ifdef _WIN32
    const char *a = getenv("APPDATA");
    return fmtdup("%s\\JDH", a && *a ? a : ".");
#else
    const char *x = getenv("XDG_CONFIG_HOME");
    if (x && *x == '/') return fmtdup("%s/jdh", x);
    const char *h = getenv("HOME");
    return fmtdup("%s/.config/jdh", h && *h ? h : ".");
#endif
}

static char *apkKeyPath(void) {
    const char *e = getenv("JDH_APK_KEY");
    if (e && *e) return xdup(e);
    char *d = cfgDir(), *p = fmtdup("%s/apk-key.json", d);
    free(d);
    return p;
}

typedef struct {
    Bb p8, cert;
    double made;
} ApkKey;

static int apkKeyRead(const char *path, ApkKey *k) {
    unsigned char *t = readAll(path, NULL);
    if (!t) return 0;
    const char *err;
    int line;
    JV *j = jparse((char *)t, &err, &line);
    const char *p8 = jgets(j, "pkcs8"), *ce = jgets(j, "cert");
    JV *m = jget(j, "made");
    if (!p8 || !ce) die("APK 서명 키 파일이 아닙니다 (pkcs8 · cert 가 없음): %s", path);
    size_t n;
    unsigned char *b = unb64(p8, &n);
    k->p8 = (Bb){b, n, n};
    b = unb64(ce, &n);
    k->cert = (Bb){b, n, n};
    k->made = m && m->k == J_NUM ? m->num : 0;
    size_t o, sn;
    if (!spkiOf(k->cert.b, k->cert.n, &o, &sn)) die("APK 서명 키 파일의 인증서를 읽지 못했습니다: %s", path);
    free(t);
    return 1;
}

static void apkKeyWrite(const char *path, const ApkKey *k) {
    char *a = b64(k->p8.b, k->p8.n), *c = b64(k->cert.b, k->cert.n);
    char *txt = fmtdup(
        "{\n \"pkcs8\": \"%s\",\n \"cert\": \"%s\",\n \"made\": %.0f,\n \"note\": \"Jawbreaker APK 서명 키 — 잃어버리면 이미 설치된 앱을 "
        "업데이트할 수 없습니다. 남에게 주지 마세요.\"\n}\n",
        a, c, k->made);
    char *dir = xdup(path);
    char *sl = strrchr(dir, '/'), *bs = strrchr(dir, '\\');
    if (bs > sl) sl = bs;
    if (sl) {
        *sl = 0;
        mkdirs(dir);
    }
    writeAll(path, txt, strlen(txt));
    free(a);
    free(c);
    free(txt);
    free(dir);
}

static void apkKeyGet(ApkKey *k, int *made) {
    char *p = apkKeyPath();
    *made = 0;
    if (!apkKeyRead(p, k)) {
        Bb p8 = {0}, spki = {0};
        rsaNew(&p8, &spki);
        k->p8 = p8;
        k->cert = certMake(&p8, &spki, "Jawbreaker");
        k->made = (double)time(NULL) * 1000.0;
        free(spki.b);
        apkKeyWrite(p, k);
        *made = 1;
        printf(
            "🔑 새 APK 서명 키를 만들어 저장했습니다: %s\n   백업해 두세요 (잃어버리면 설치된 앱을 업데이트할 수 없음 · jdh apk-key export <파일>)\n",
            p);
    }
    free(p);
}
