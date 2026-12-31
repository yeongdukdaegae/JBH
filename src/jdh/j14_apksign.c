/* j14_apksign.c — APK · AAB 서명 · jdh build apk
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ----- APK 서명 v2 ----- */
static void lp(Bb *o, const Bb *x) {
    bbU32(o, (uint32_t)x->n);
    bbBb(o, x);
}

static void v2digest(Bb *secs[3], unsigned char out[32]) {
    Bb all = {0};
    int nch = 0;
    Bb ch = {0};
    for (int s = 0; s < 3; s++)
        for (size_t i = 0; i < secs[s]->n || (i == 0 && !secs[s]->n && 0); i += 1048576) {
            size_t k = secs[s]->n - i < 1048576 ? secs[s]->n - i : 1048576;
            Bb c = {0};
            bbU8(&c, 0xa5);
            bbU32(&c, (uint32_t)k);
            bbPut(&c, secs[s]->b + i, k);
            unsigned char h[32];
            sha256raw(c.b, c.n, h);
            bbPut(&ch, h, 32);
            nch++;
            free(c.b);
        }
    bbU8(&all, 0x5a);
    bbU32(&all, (uint32_t)nch);
    bbBb(&all, &ch);
    sha256raw(all.b, all.n, out);
    free(all.b);
    free(ch.b);
}

static Bb apkSign(Bb *body, Bb *cd, Bb *eocd, const ApkKey *k) {
    Bb *secs[3] = {body, cd, eocd};
    unsigned char dg[32];
    v2digest(secs, dg);
    const uint32_t ALG = 0x0103;
    Bb dgv = {0};
    bbPut(&dgv, dg, 32);
    Bb d1 = {0};
    bbU32(&d1, ALG);
    lp(&d1, &dgv);
    Bb d2 = {0};
    lp(&d2, &d1);
    Bb digests = {0};
    lp(&digests, &d2);
    Bb c1 = {0};
    lp(&c1, &k->cert);
    Bb certs = {0};
    lp(&certs, &c1);
    Bb none = {0};
    Bb attrs = {0};
    lp(&attrs, &none);
    Bb signedData = {0};
    bbBb(&signedData, &digests);
    bbBb(&signedData, &certs);
    bbBb(&signedData, &attrs);
    Bb sig = rsaSign(k->p8.b, k->p8.n, signedData.b, signedData.n);
    Bb s1 = {0};
    bbU32(&s1, ALG);
    lp(&s1, &sig);
    Bb s2 = {0};
    lp(&s2, &s1);
    Bb sigs = {0};
    lp(&sigs, &s2);
    size_t so, sn;
    spkiOf(k->cert.b, k->cert.n, &so, &sn);
    Bb spk = {0};
    bbPut(&spk, k->cert.b + so, sn);
    Bb signer = {0};
    lp(&signer, &signedData);
    bbBb(&signer, &sigs);
    lp(&signer, &spk);
    Bb s3 = {0};
    lp(&s3, &signer);
    Bb value = {0};
    lp(&value, &s3);
    Bb pair = {0};
    bbU64(&pair, 4 + value.n);
    bbU32(&pair, 0x7109871a);
    bbBb(&pair, &value);
    uint64_t size = pair.n + 8 + 16;
    Bb block = {0};
    bbU64(&block, size);
    bbBb(&block, &pair);
    bbU64(&block, size);
    bbPut(&block, "APK Sig Block 42", 16);
    put32at(eocd->b + 16, (uint32_t)(body->n + block.n));
    Bb out = {0};
    bbBb(&out, body);
    bbBb(&out, &block);
    bbBb(&out, cd);
    bbBb(&out, eocd);
    return out;
}

static char *apkPkgOf(const char *name) {
    char s[40];
    int n = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p && n < 30; p++) {
        unsigned c = *p;
        if (c >= 'A' && c <= 'Z') c += 32;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) s[n++] = (char)c;
    }
    s[n] = 0;
    if (n && s[0] >= 'a' && s[0] <= 'z') return fmtdup("com.jawbreaker.%s", s);
    uint32_t h = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++) h = h * 31 + *p;
    char b36[16];
    int k = 0;
    do {
        int d = h % 36;
        b36[k++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        h /= 36;
    } while (h);
    b36[k] = 0;
    for (int i = 0; i < k / 2; i++) {
        char t = b36[i];
        b36[i] = b36[k - 1 - i];
        b36[k - 1 - i] = t;
    }
    return fmtdup("com.jawbreaker.game%s", b36);
}

static int pkgOk(const char *p) {
    int parts = 0;
    const char *q = p;
    for (;;) {
        if (!isalpha((unsigned char)*q)) return 0;
        while (isalnum((unsigned char)*q) || *q == '_') q++;
        parts++;
        if (!*q) break;
        if (*q != '.') return 0;
        q++;
    }
    return parts >= 2;
}

/* ----- AAB 서명 = JAR 서명 (META-INF/MANIFEST.MF · JBKEY.SF · JBKEY.RSA) — 업로드 키 = APK 서명 키 ----- */
static void mfLine(Bb *o, const char *k, const char *v) { /* 한 줄 72 바이트까지 (넘으면 다음 줄 앞에 빈칸) */
    char *t = fmtdup("%s: %s", k, v);
    size_t n = strlen(t), at = 0, room = 70;
    while (n - at > room) {
        bbPut(o, t + at, room);
        bbPut(o, "\r\n ", 3);
        at += room;
        room = 69;
    }
    bbPut(o, t + at, n - at);
    bbPut(o, "\r\n", 2);
    free(t);
}

static void mfDigest(Bb *o, const char *k, const unsigned char *p, size_t n) {
    unsigned char h[32];
    sha256raw(p, n, h);
    char *t = b64(h, 32);
    mfLine(o, k, t);
    free(t);
}

static Bb jarPkcs7(const Bb *sf, const ApkKey *k) {
    Bb sig = rsaSign(k->p8.b, k->p8.n, sf->b, sf->n);
    /* 인증서에서 일련번호 · 발급자를 그대로 (tbs 의 1 · 3 번째 원소, 0 번째 = 버전) */
    const unsigned char *c = k->cert.b;
    size_t l, p = derHdr(c, 0, &l);
    p += derHdr(c, p, &l);
    size_t at[4], ln[4];
    for (int i = 0; i < 4; i++) {
        size_t h = derHdr(c, p, &l);
        at[i] = p;
        ln[i] = h + l;
        p += h + l;
    }
    int v3 = c[at[0]] == 0xa0;
    Bb iss = {0}, ser = {0};
    bbPut(&ser, c + at[v3], ln[v3]);
    bbPut(&iss, c + at[v3 + 2], ln[v3 + 2]);
    unsigned char one = 1;
    Bb is[2] = {iss, ser}, a1[2] = {derOid("2.16.840.1.101.3.4.2.1"), derRaw(0x05, NULL, 0)},
       a2[2] = {derOid("1.2.840.113549.1.1.1"), derRaw(0x05, NULL, 0)};
    Bb si[5] = {derRaw(0x02, &one, 1), derSeq(is, 2), derSeq(a1, 2), derSeq(a2, 2), derRaw(0x04, sig.b, sig.n)};
    free(sig.b);
    Bb signer = derSeq(si, 5), signers = der(0x31, &signer);
    free(signer.b);
    Bb a3[2] = {derOid("2.16.840.1.101.3.4.2.1"), derRaw(0x05, NULL, 0)};
    Bb alg = derSeq(a3, 2), algs = der(0x31, &alg);
    free(alg.b);
    Bb ci[1] = {derOid("1.2.840.113549.1.7.1")};
    Bb sd[5] = {derRaw(0x02, &one, 1), algs, derSeq(ci, 1), der(0xa0, &k->cert), signers};
    Bb sdq = derSeq(sd, 5), ex = der(0xa0, &sdq);
    free(sdq.b);
    Bb top[2] = {derOid("1.2.840.113549.1.7.2"), ex};
    return derSeq(top, 2);
}

static void jarSign(const ZEnt *e, int ne, const ApkKey *k, Bb *mf, Bb *sf, Bb *rsa) {
    Bb secs = {0};
    mfLine(mf, "Manifest-Version", "1.0");
    mfLine(mf, "Created-By", "1.0 (jdh)");
    bbPut(mf, "\r\n", 2);
    size_t mainN = mf->n;
    for (int i = 0; i < ne; i++) {
        size_t a = mf->n;
        mfLine(mf, "Name", e[i].name);
        mfDigest(mf, "SHA-256-Digest", e[i].data, e[i].n);
        bbPut(mf, "\r\n", 2);
        mfLine(&secs, "Name", e[i].name);
        mfDigest(&secs, "SHA-256-Digest", mf->b + a, mf->n - a);
        bbPut(&secs, "\r\n", 2);
    }
    mfLine(sf, "Signature-Version", "1.0");
    mfLine(sf, "Created-By", "1.0 (jdh)");
    mfDigest(sf, "SHA-256-Digest-Manifest-Main-Attributes", mf->b, mainN);
    mfDigest(sf, "SHA-256-Digest-Manifest", mf->b, mf->n);
    bbPut(sf, "\r\n", 2);
    bbBb(sf, &secs);
    free(secs.b);
    *rsa = jarPkcs7(sf, k);
}

typedef struct {
    const char *out, *lang, *label, *pkg, *vname, *orient, *icon, *ram, *html;
    long vcode;
    int editor, aab;
} ApkOpt;

static int cmdBuildApk(const char *projArg, ApkOpt *o) {
    /* --html 파일: 프로젝트 대신 그 HTML 을 그대로 넣음 (JawBreaker Lite 같은 완성된 페이지) · --editor = 편집기 모드
     * (글자판 · 전체 화면 숨김 없음) */
    const char *pd = o->html ? "." : projDir(projArg);
    char *sdk = sdkDir();
    if (!sdk) die("jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
    const char *te = getenv("JDH_APK_TEMPLATE");
    char *tp = te && *te ? xdup(te) : fmtdup("%s/apk/apk-tpl.json", sdk);
    unsigned char *tt = readAll(tp, NULL);
    if (!tt) die("Android 실행기 틀이 없습니다: %s — JDH 를 다시 설치해 주세요", tp);
    const char *err;
    int line;
    JV *tj = jparse((char *)tt, &err, &line);
    const char *tdex = jgets(tj, "dex"), *tarsc = jgets(tj, "arsc"), *ticon = jgets(tj, "icon");
    if (!tdex || !tarsc || !ticon) die("Android 실행기 틀이 올바르지 않습니다: %s", tp);
    char *name = NULL;
    if (o->html) {
        const char *b = strrchr(o->html, '/'), *b2 = strrchr(o->html, '\\');
        if (b2 > b) b = b2;
        name = xdup(b ? b + 1 : o->html);
        char *d = strrchr(name, '.');
        if (d) *d = 0;
    } else name = projField(pd, "name");
    const char *nm = name && *name ? name : "Jawbreaker";
    const char *label = o->label && *o->label ? o->label : nm;
    char *pkg = o->pkg && *o->pkg ? xdup(o->pkg) : apkPkgOf(nm);
    if (!pkgOk(pkg)) die("패키지 이름은 영문 · 숫자 · _ 로 된 두 마디 이상입니다 (예: com.example.game): %s", pkg);
    long vc = o->vcode ? o->vcode : 1;
    if (vc < 1 || vc > 2100000000) die("버전 번호는 1 이상의 정수입니다: %ld", vc);
    const char *vn = o->vname && *o->vname ? o->vname : "1.0";
    const char * or = o->orient && *o->orient ? o->orient : "auto";
    int orient = !strcmp(or, "auto") ? 10 : !strcmp(or, "portrait") ? 7 : !strcmp(or, "landscape") ? 6 : -1;
    if (orient < 0) die("화면 방향은 auto · landscape · portrait 중 하나입니다: %s", or);
    /* 아이콘: 프로젝트의 PNG (그대로 · 크기는 Android 가 맞춤) */
    size_t iconN;
    unsigned char *icon = NULL;
    if (o->icon && *o->icon) {
        /* --html 이면 지금 폴더 기준 */
        char *ip = o->html ? xdup(o->icon) : fmtdup("%s/%s", pd, o->icon);
        icon = readAll(ip, &iconN);
        free(ip);
        if (!icon) die("아이콘 그림이 없습니다: %s", o->icon);
        if (iconN < 8 || memcmp(icon, "\x89PNG", 4)) die("아이콘은 PNG 그림만 씁니다: %s", o->icon);
    } else { /* --icon 이 없으면 프로젝트 아이콘 — project.jbs 의 icon = … (PNG · ICO 안의 PNG) · 없으면 icon.png */
        int ipng;
        char *ifrom = NULL;
        icon = projIcon(pd, 1, &iconN, &ipng, &ifrom);
        if (icon && !ipng) {
            free(icon);
            icon = NULL;
        }
        if (icon) printf("  아이콘: 프로젝트의 %s\n", ifrom);
        free(ifrom);
    }
    int nf = 0, net = 0, grant = 0;
    Sb html = {0};
    if (o->html) {
        size_t hn;
        unsigned char *hb = readAll(o->html, &hn);
        if (!hb) die("HTML 파일이 없습니다: %s", o->html);
        html.s = (char *)hb;
        html.n = hn;
    } else {
        html = gameHtml(pd, o->lang, o->ram, &nf, &net, &grant);
        if (!net && (codeConnects(pd) || codeUsesLocmitt(pd))) net = 1;
    }
    (void)nf;
    (void)grant; /* zer.connect (서버 · 백엔드에 접속) 를 쓰면 INTERNET 권한 · ws:// 허용 */
    AxEl *mx = apkManifest(pkg, (uint32_t)vc, vn, label, orient, net, o->html ? o->editor : codeAlerts(pd), o->editor);
    size_t dn, an, in;
    unsigned char *dex = unb64(tdex, &dn), *arsc = unb64(tarsc, &an), *dicon = unb64(ticon, &in);
    ApkKey key;
    int made;
    const char *ext = o->aab ? "aab" : "apk";
    char *out = o->out ? xdup(o->out) : o->html ? fmtdup("%s.%s", nm, ext) : fmtdup("%s/%s.%s", pd, projName(pd), ext);
    if (o->aab) {
        Bb pm = {0};
        axProto(&pm, mx, 1);
        Bb rs = aabResources(pkg), cf = aabConfig(), mf = {0}, sf = {0}, rsa = {0}, body = {0}, cd = {0}, eocd = {0};
        ZEnt e[10] = {{"BundleConfig.pb", cf.b, cf.n},
                      {"base/manifest/AndroidManifest.xml", pm.b, pm.n},
                      {"base/dex/classes.dex", dex, dn},
                      {"base/resources.pb", rs.b, rs.n},
                      {"base/res/drawable/icon.png", icon ? icon : dicon, icon ? iconN : in},
                      {"base/assets/index.html", (unsigned char *)html.s, html.n}};
        int ne = 6;
        if (o->editor) e[ne++] = (ZEnt){"base/assets/jbeditor.txt", (unsigned char *)"1", 1};
        apkKeyGet(&key, &made);
        jarSign(e, ne, &key, &mf, &sf, &rsa);
        memmove(e + 3, e, (size_t)ne * sizeof *e);
        ne += 3; /* 서명 파일은 맨 앞에 */
        e[0] = (ZEnt){"META-INF/MANIFEST.MF", mf.b, mf.n};
        e[1] = (ZEnt){"META-INF/JBKEY.SF", sf.b, sf.n};
        e[2] = (ZEnt){"META-INF/JBKEY.RSA", rsa.b, rsa.n};
        apkZip(e, ne, &body, &cd, &eocd);
        bbBb(&body, &cd);
        bbBb(&body, &eocd);
        writeAll(out, body.b, body.n);
        printf(
            "✔ 만들었습니다: %s (%.1f MB · %s · 버전 %s (%ld)%s)\n  Google Play Console 에 올리는 파일입니다 (휴대폰에 바로 설치하려면 jdh "
            "build apk) · 올릴 때마다 버전 번호를 더 크게\n",
            out, body.n / 1048576.0, pkg, vn, vc, net ? " · 인터넷 권한" : "");
        if (!(o->pkg && *o->pkg))
            printf(
                "  ⚠ 패키지 이름 %s 는 자동으로 만든 것입니다. Google Play 에 한 번 올리면 바꿀 수 없습니다 — 자기 이름으로 정하려면 --pkg com.내이름.게임\n",
                pkg);
        return 0;
    }
    Bb man = axml(mx);
    ZEnt e[6] = {{"AndroidManifest.xml", man.b, man.n},
                 {"classes.dex", dex, dn},
                 {"resources.arsc", arsc, an},
                 {"res/drawable/icon.png", icon ? icon : dicon, icon ? iconN : in},
                 {"assets/index.html", (unsigned char *)html.s, html.n},
                 {"assets/jbeditor.txt", (unsigned char *)"1", 1}};
    Bb body = {0}, cd = {0}, eocd = {0};
    apkZip(e, o->editor ? 6 : 5, &body, &cd, &eocd);
    apkKeyGet(&key, &made);
    Bb apk = apkSign(&body, &cd, &eocd, &key);
    writeAll(out, apk.b, apk.n);
    printf(
        "✔ 만들었습니다: %s (%.1f MB · %s · 버전 %s (%ld)%s)\n  휴대폰으로 옮겨 열면 설치됩니다 (Android 7.0 이상 · \"출처를 알 수 없는 앱\" 허용)\n",
        out, apk.n / 1048576.0, pkg, vn, vc, net ? " · 인터넷 권한" : "");
    return 0;
}

/* jdh apk-key [path | export <파일> | import <파일>] — APK 서명 키 (웹 판의 키 파일과 같은 꼴) */
static int cmdApkKey(const char *what, const char *file) {
    char *p = apkKeyPath();
    if (!what || !strcmp(what, "path")) {
        ApkKey k;
        int have = apkKeyRead(p, &k);
        printf("%s%s\n", p, have ? "" : "  (아직 없음 — 처음 APK 를 만들 때 생김)");
        if (have) printf("made %.0f\n", k.made);
        return 0;
    }
    if (!strcmp(what, "export")) {
        if (!file) die("jdh apk-key export <파일>");
        size_t n;
        unsigned char *b = readAll(p, &n);
        if (!b) die("저장된 서명 키가 없습니다: %s", p);
        writeAll(file, b, n);
        printf("✔ 서명 키를 내보냈습니다: %s\n", file);
        return 0;
    }
    if (!strcmp(what, "import")) {
        if (!file) die("jdh apk-key import <파일>");
        ApkKey k;
        if (!apkKeyRead(file, &k)) die("키 파일을 읽지 못했습니다: %s", file);
        Bb t = rsaSign(k.p8.b, k.p8.n, (const unsigned char *)"jdh", 3);
        free(t.b); /* 서명이 되는 키인지 */
        apkKeyWrite(p, &k);
        printf("✔ 서명 키를 가져왔습니다: %s\n", p);
        return 0;
    }
    die("jdh apk-key [path | export <파일> | import <파일>]");
    return 1;
}
