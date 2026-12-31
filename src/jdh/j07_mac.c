/* j07_mac.c — 맥 묶음 (.app)
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- 맥 (.app) ----------
 *   게임.app/Contents/{Info.plist · MacOS/게임 · Resources/game.jbp · Resources/icon.icns · Frameworks/SDL2.framework}
 *   프로젝트는 실행 파일 밖 (끝에 붙이면 서명이 깨짐) · 결과 = zip (Windows 에서 만들어도 실행 권한이 들어가게 zip 의
 *     유닉스 속성으로) */
static int MAC_SLICE; /* universal 을 만들 때 한 CPU 몫: 실행기만 (프로젝트 · .app 없이) */

static void macPayloadFile(const char *path, const char *pd) {
    remove(path);
    FILE *f = fopen(path, "wb");
    if (!f) die("파일을 만들 수 없습니다: %s", path);
    fclose(f);
    appendPayload(path, pd);
}

static uint32_t rdLE32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void wrBE32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

/* arm64 + x64 Mach-O 두 개 → fat (universal) — 머리 + 16 KB 맞춘 두 조각 (조각마다 서명은 그대로) */
static void macFat(const char *a, const char *x, const char *out) {
    size_t na, nx;
    unsigned char *A = readAll(a, &na), *X = readAll(x, &nx);
    if (!A || !X || na < 32 || nx < 32 || rdLE32(A) != 0xFEEDFACFu || rdLE32(X) != 0xFEEDFACFu)
        die("맥 실행기 조각을 읽지 못했습니다");
    size_t al = 16384, oa = al, ox = (oa + nx + al - 1) / al * al;
    unsigned char h[48] = {0};
    wrBE32(h, 0xCAFEBABEu);
    wrBE32(h + 4, 2);
    unsigned char *e = h + 8;
    wrBE32(e, rdLE32(X + 4));
    wrBE32(e + 4, rdLE32(X + 8) & 0x00FFFFFFu);
    wrBE32(e + 8, (uint32_t)oa);
    wrBE32(e + 12, (uint32_t)nx);
    wrBE32(e + 16, 14);
    e += 20;
    wrBE32(e, rdLE32(A + 4));
    wrBE32(e + 4, rdLE32(A + 8) & 0x00FFFFFFu);
    wrBE32(e + 8, (uint32_t)ox);
    wrBE32(e + 12, (uint32_t)na);
    wrBE32(e + 16, 14);
    /* x64 먼저 · arm64 뒤 (Apple 의 lipo 와 같은 차례) */
    size_t tot = ox + na;
    unsigned char *o = calloc(1, tot);
    if (!o) die("메모리가 부족합니다");
    memcpy(o, h, 48);
    memcpy(o + oa, X, nx);
    memcpy(o + ox, A, na);
    writeAll(out, o, tot);
    free(o);
    free(A);
    free(X);
#ifdef __APPLE__
    /* x64 조각에는 링커 서명이 없음 → 맥에서는 통째로 ad-hoc 서명 */
    {
        char *c = fmtdup("codesign --force -s - \"%s\" >/dev/null 2>&1", out);
        if (system(c)) {
        }
        free(c);
    }
#endif
}

static void macZipAdd(Bb *body, Bb *cd, int *ne, const char *name, const unsigned char *data, size_t n, unsigned mode) {
    size_t nl = strlen(name);
    uint32_t crc = data ? crc32b(data, n) : 0, off = (uint32_t)body->n;
    bbU32(body, 0x04034b50);
    bbU16(body, 20);
    bbU16(body, 0x0800);
    bbU16(body, 0);
    bbU16(body, 0);
    bbU16(body, 0x21);
    bbU32(body, crc);
    bbU32(body, (uint32_t)n);
    bbU32(body, (uint32_t)n);
    bbU16(body, (unsigned)nl);
    bbU16(body, 0);
    bbPut(body, name, nl);
    if (n) bbPut(body, data, n);
    /* 만든 곳 = 유닉스 (3) → 속성 = 권한 */
    bbU32(cd, 0x02014b50);
    bbU16(cd, 0x0314);
    bbU16(cd, 20);
    bbU16(cd, 0x0800);
    bbU16(cd, 0);
    bbU16(cd, 0);
    bbU16(cd, 0x21);
    bbU32(cd, crc);
    bbU32(cd, (uint32_t)n);
    bbU32(cd, (uint32_t)n);
    bbU16(cd, (unsigned)nl);
    bbU16(cd, 0);
    bbU16(cd, 0);
    bbU16(cd, 0);
    bbU16(cd, 0);
    bbU32(cd, (uint32_t)mode << 16);
    bbU32(cd, off);
    bbPut(cd, name, nl);
    (*ne)++;
}

static void plistEsc(char **o, const char *t) {
    for (; *t; t++) {
        if (*t == '&') *o = catf(*o, "&amp;");
        else if (*t == '<') *o = catf(*o, "&lt;");
        else if (*t == '>') *o = catf(*o, "&gt;");
        else *o = catf(*o, "%c", *t);
    }
}

/* bin = 이 대상의 실행기 · out = .zip (기본) 또는 .app 폴더 */
static void macPackage(const char *pd, const char *rt, const char *bin, const char *outArg) {
    char *name = projName(pd), *bd = fmtdup("%s/build/jdh/mac", pd);
    mkdirs(bd);
    int asApp = endsWith(outArg, ".app");
    char *app = asApp ? xdup(outArg) : fmtdup("%s/%s.app", bd, name);
    char *mo = fmtdup("%s/Contents/MacOS", app), *re = fmtdup("%s/Contents/Resources", app),
         *fw = fmtdup("%s/Contents/Frameworks", app);
    mkdirs(mo);
    mkdirs(re);
    mkdirs(fw);
    char *exe = fmtdup("%s/%s", mo, name);
    remove(exe);
    copyFile(bin, exe);
#ifndef _WIN32
    chmod(exe, 0755);
#endif
    char *pl = fmtdup("%s/game.jbp", re);
    macPayloadFile(pl, pd);
    /* 아이콘: 프로젝트의 icon (PNG · ICO 의 PNG 칸) → icns (PNG 를 그대로 담는 칸) · 없으면 기본 아이콘의 가장 큰 PNG */
    size_t il = 0;
    int ipng = 0;
    char *from = NULL;
    unsigned char *ib = projIcon(pd, 1, &il, &ipng, &from);
    if (!ib) {
        char *dp = fmtdup("%s/win/icon.png", rt);
        ib = readAll(dp, &il);
        free(dp);
    }
    if (!ib) {
        char *di = fmtdup("%s/win/icon.ico", rt);
        size_t n;
        unsigned char *b = readAll(di, &n);
        if (b && isIco(b, n)) {
            int cnt = b[4] | b[5] << 8, bw = -1;
            size_t bo = 0, bn = 0;
            for (int i = 0; i < cnt && 6 + 16 * (size_t)(i + 1) <= n; i++) {
                const unsigned char *e = b + 6 + 16 * i;
                size_t sz = e[8] | e[9] << 8 | e[10] << 16 | (size_t)e[11] << 24,
                       of = e[12] | e[13] << 8 | e[14] << 16 | (size_t)e[15] << 24;
                int ew = e[0] ? e[0] : 256;
                if (of + sz <= n && sz > 8 && !memcmp(b + of, "\x89PNG", 4) && ew > bw) {
                    bw = ew;
                    bo = of;
                    bn = sz;
                }
            }
            if (bw > 0) {
                ib = malloc(bn);
                memcpy(ib, b + bo, bn);
                il = bn;
            }
        }
        free(b);
        free(di);
    }
    int hasIcon = 0;
    if (ib) {
        int w, h;
        if (pngWH(ib, il, &w, &h)) {
            const char *ty = w >= 1024 ? "ic10" : w >= 512 ? "ic09" : w >= 256 ? "ic08" : "ic07";
            Bb ic = {0};
            unsigned char hd[8];
            memcpy(hd, "icns", 4);
            wrBE32(hd + 4, (uint32_t)(16 + il));
            bbPut(&ic, hd, 8);
            memcpy(hd, ty, 4);
            wrBE32(hd + 4, (uint32_t)(8 + il));
            bbPut(&ic, hd, 8);
            bbPut(&ic, ib, il);
            char *ip = fmtdup("%s/icon.icns", re);
            writeAll(ip, ic.b, ic.n);
            free(ip);
            free(ic.b);
            hasIcon = 1;
            printf("  아이콘: %s\n", from ? from : "기본 아이콘");
        }
        free(ib);
    }
    /* SDL2: SDK 의 runtime/mac/SDL2.framework (SDL 공식 맥 판 그대로 · arm64 + x64 · 서명 보존) — 없으면 넣지 않고 알림 */
    const char *se = getenv("JDH_SDL_MAC");
    char *sdl = se && *se ? xdup(se) : fmtdup("%s/mac/SDL2.framework/Versions/A/SDL2", rt);
    char *fwd = fmtdup("%s/SDL2.framework/Versions/A/Resources", fw);
    mkdirs(fwd);
    char *fsdl = fmtdup("%s/SDL2.framework/Versions/A/SDL2", fw), *fpl = fmtdup("%s/Info.plist", fwd), *spl = xdup(sdl);
    remove(fsdl);
    {
        char *sl = strrchr(spl, '/');
        if (sl) {
            *sl = 0;
            char *t = fmtdup("%s/Resources/Info.plist", spl);
            free(spl);
            spl = t;
        }
    }
    int hasSdl = isFile(sdl), hasSpl = hasSdl && isFile(spl);
    if (hasSpl) copyFile(spl, fpl);
    if (hasSdl) {
        copyFile(sdl, fsdl);
#ifndef _WIN32
        chmod(fsdl, 0755);
#endif
    } else
        printf(
            "  ⚠ 맥용 SDL2 가 없어 (%s) .app 에 넣지 못했습니다 — 이대로는 맥에서 열리지 않습니다 (JDH 를 다시 설치하거나 JDH_SDL_MAC)\n",
            sdl);
    /* Info.plist */
    char *bid = xdup("com.jawbreaker.");
    for (const char *q = name; *q; q++) {
        unsigned char c = (unsigned char)*q;
        bid = catf(bid, "%c", isalnum(c) ? c : '-');
    }
    char *ver = projField(pd, "version");
    if (!ver || !*ver) {
        free(ver);
        ver = xdup("1.0");
    }
    char *ip =
        xdup("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
             "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\">\n<dict>\n");
    ip = catf(ip, "  <key>CFBundleExecutable</key><string>");
    plistEsc(&ip, name);
    ip = catf(ip, "</string>\n");
    ip = catf(ip, "  <key>CFBundleName</key><string>");
    plistEsc(&ip, name);
    ip = catf(ip, "</string>\n");
    ip = catf(ip, "  <key>CFBundleDisplayName</key><string>");
    plistEsc(&ip, name);
    ip = catf(ip, "</string>\n");
    ip = catf(ip, "  <key>CFBundleIdentifier</key><string>%s</string>\n", bid);
    ip = catf(ip, "  <key>CFBundleShortVersionString</key><string>");
    plistEsc(&ip, ver);
    ip = catf(ip, "</string>\n  <key>CFBundleVersion</key><string>");
    plistEsc(&ip, ver);
    ip = catf(ip, "</string>\n");
    ip = catf(
        ip,
        "  <key>CFBundlePackageType</key><string>APPL</string>\n  <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>\n");
    ip = catf(ip, "  <key>LSMinimumSystemVersion</key><string>11.0</string>\n  "
                  "<key>NSHighResolutionCapable</key><true/>\n  "
                  "<key>LSApplicationCategoryType</key><string>public.app-category.games</string>\n");
    if (hasIcon) ip = catf(ip, "  <key>CFBundleIconFile</key><string>icon</string>\n");
    ip = catf(ip, "</dict>\n</plist>\n");
    char *ipf = fmtdup("%s/Contents/Info.plist", app);
    writeAll(ipf, ip, strlen(ip));
    if (asApp) printf("✔ 만들었습니다: %s (%s)\n", app, targetName());
    else {
        char *out = endsWith(outArg, ".zip") ? xdup(outArg) : fmtdup("%s-mac.zip", outArg);
        Bb body = {0}, cd = {0}, eo = {0};
        int ne = 0;
        const char *dirs[] = {"",
                              "/Contents",
                              "/Contents/MacOS",
                              "/Contents/Resources",
                              "/Contents/Frameworks",
                              "/Contents/Frameworks/SDL2.framework",
                              "/Contents/Frameworks/SDL2.framework/Versions",
                              "/Contents/Frameworks/SDL2.framework/Versions/A",
                              "/Contents/Frameworks/SDL2.framework/Versions/A/Resources"};
        for (int i = 0; i < (hasSdl ? 9 : 5); i++) {
            char *d = fmtdup("%s.app%s/", name, dirs[i]);
            macZipAdd(&body, &cd, &ne, d, NULL, 0, 040755);
            free(d);
        }

        struct {
            const char *src, *rel;
            unsigned mode;
        } F[] = {{ipf, "Contents/Info.plist", 0100644},
                 {exe, NULL, 0100755},
                 {pl, "Contents/Resources/game.jbp", 0100644},
                 {hasIcon ? "icon" : NULL, "Contents/Resources/icon.icns", 0100644},
                 {hasSdl ? fsdl : NULL, "Contents/Frameworks/SDL2.framework/Versions/A/SDL2", 0100755},
                 {hasSpl ? fpl : NULL, "Contents/Frameworks/SDL2.framework/Versions/A/Resources/Info.plist", 0100644}};

        for (int i = 0; i < 6; i++) {
            if (!F[i].src) continue;
            char *src = i == 3 ? fmtdup("%s/icon.icns", re) : xdup(F[i].src);
            char *rel = F[i].rel ? fmtdup("%s.app/%s", name, F[i].rel) : fmtdup("%s.app/Contents/MacOS/%s", name, name);
            size_t n;
            unsigned char *b = readAll(src, &n);
            if (!b) die("파일을 읽을 수 없습니다: %s", src);
            macZipAdd(&body, &cd, &ne, rel, b, n, F[i].mode);
            free(b);
            free(src);
            free(rel);
        }
        bbU32(&eo, 0x06054b50);
        bbU16(&eo, 0);
        bbU16(&eo, 0);
        bbU16(&eo, (unsigned)ne);
        bbU16(&eo, (unsigned)ne);
        bbU32(&eo, (uint32_t)cd.n);
        bbU32(&eo, (uint32_t)body.n);
        bbU16(&eo, 0);
        FILE *f = fopen(out, "wb");
        if (!f) die("파일을 만들 수 없습니다: %s", out);
        fwrite(body.b, 1, body.n, f);
        fwrite(cd.b, 1, cd.n, f);
        fwrite(eo.b, 1, eo.n, f);
        if (fclose(f)) die("파일을 쓰다가 실패했습니다: %s", out);
        printf("✔ 만들었습니다: %s (%.1f MB · %s · %s.app)\n", out, (body.n + cd.n + eo.n) / 1048576.0, targetName(),
               name);
        printf(
            "  맥에서 처음 열 때 「확인되지 않은 개발자」 경고가 나오면: 시스템 설정 › 개인정보 보호 및 보안 › 「그래도 열기」 (터미널: xattr -cr %s.app)\n",
            name);
        free(body.b);
        free(cd.b);
        free(eo.b);
        free(out);
    }
    free(name);
    free(bd);
    free(app);
    free(mo);
    free(re);
    free(fw);
    free(exe);
    free(pl);
    free(sdl);
    free(fsdl);
    free(fwd);
    free(fpl);
    free(spl);
    free(bid);
    free(ver);
    free(ip);
    free(ipf);
}

/* 리눅스 · 맥 파이썬 묶음 (sdk/python-unix/ · tools/pybundle.py) 안의 대상 폴더 이름 — 실행기 (py.c 의 JB_PYTARGET)
 * 와 같음 */
static const char *pyTargetDir(int t) {
    return t == TG_LINUX_ARM64 ? "linux-arm64"
           : t == TG_LINUX_X64 ? "linux-x64"
           : t == TG_MAC_X64   ? "mac-x64"
                               : "mac-arm64";
}

static int PY_MISS;

static void pyBundleSet(char *dir) {
    PY_BUNDLE = dir;
    for (int i = 0; i < 4; i++) PY_SUB[i] = NULL;
    if (TARGET == TG_WIN) return;
    PY_SUB[0] = "common";
    PY_SUB[1] = pyTargetDir(TARGET == TG_MAC ? TG_MAC_ARM64 : TARGET);
    if (TARGET == TG_MAC) PY_SUB[2] = "mac-x64";
}

static int hasBytes(const unsigned char *b, size_t n, const char *k) {
    size_t m = strlen(k);
    for (size_t i = 0; i + m <= n; i++)
        if (b[i] == (unsigned char)k[0] && !memcmp(b + i, k, m)) return 1;
    return 0;
}
