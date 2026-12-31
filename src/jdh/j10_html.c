/* j10_html.c — jdh build html · SHA-256
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static char *projField(const char *pd, const char *key) { /* project.jbs 의 "키 = 값" (없으면 NULL) */
    char *p = fmtdup("%s/project.jbs", pd);
    unsigned char *t = readAll(p, NULL);
    free(p);
    if (!t) return NULL;
    size_t kl = strlen(key);
    char *val = NULL;
    for (char *ln = strtok((char *)t, "\n"); ln; ln = strtok(NULL, "\n")) {
        while (*ln == ' ' || *ln == '\t') ln++;
        if (!strncmp(ln, key, kl) && (ln[kl] == ' ' || ln[kl] == '\t' || ln[kl] == '=')) {
            char *eq = strchr(ln, '=');
            if (eq) {
                eq++;
                while (*eq == ' ' || *eq == '\t') eq++;
                size_t L = strlen(eq);
                while (L && (eq[L - 1] == '\r' || eq[L - 1] == ' ' || eq[L - 1] == '\t')) eq[--L] = 0;
                val = xdup(eq);
            }
        }
    }
    free(t);
    return val;
}

static const char *uiLang(void) {
    const char *e = getenv("JDH_LANG");
    if (e && *e) return e;
#ifdef _WIN32
    LANGID id = GetUserDefaultUILanguage();
    WORD pri = PRIMARYLANGID(id), sub = SUBLANGID(id);
    return pri == LANG_KOREAN     ? "ko"
           : pri == LANG_JAPANESE ? "ja"
           : pri == LANG_CHINESE
               ? (sub == SUBLANG_CHINESE_SIMPLIFIED || sub == SUBLANG_CHINESE_SINGAPORE ? "zh-CN" : "zh-TW")
               : "en";
#else
    return "ko";
#endif
}

/* 게임 HTML 한 파일 (HTML 만들기 · APK 의 assets/index.html) — ram: 램 한도 ("auto" · MB · "0" = 무제한 · NULL = 틀
 * 그대로) */
/* HTML · APK 의 엔진 (C 엔진 wasm · runtime/wasm) — 라이브러리 (.jbx · Use c · cpp) 가 없으면 미리 만든 SDK 의 wasm/jbw.wasm,
 *   있으면 EXE 처럼 엔진 소스 + 라이브러리 C + 표를 wasm32-wasi 로 같이 컴파일하고 wasm-opt --asyncify
 *     (runtime/wasm/build.sh 와 같은 설정)
 *   돌려줌: wasm 파일 경로 · 같은 라이브러리면 다시 컴파일하지 않음 (build/jdh/wasm/game.wasm.key) */
/* 폴더 안의 .c · .h 전부 (하위 폴더 포함) 의 이름 · 크기 · 수정 시각 → 해시 (엔진 캐시 열쇠) */
static unsigned srcTreeHash(const char *dir, int depth) {
    unsigned h = 2166136261u;
    DIR *d = opendir(dir);
    if (!d || depth > 4) {
        if (d) closedir(d);
        return h;
    }
    struct dirent *e;
    while ((e = readdir(d))) {
        const char *n = e->d_name;
        if (n[0] == '.') continue;
        char *p = fmtdup("%s/%s", dir, n);
        struct stat st;
        if (!stat(p, &st)) {
            unsigned x = 0;
            if (S_ISDIR(st.st_mode)) x = srcTreeHash(p, depth + 1);
            else if (endsWith(n, ".c") || endsWith(n, ".h") || endsWith(n, ".inc")) {
                char *k = fmtdup("%s %lld %lld", n, (long long)st.st_size, (long long)st.st_mtime);
                for (const char *c = k; *c; c++) x = (x ^ (unsigned char)*c) * 16777619u;
                free(k);
            }
            h += x * 2654435761u;
        } /* 더하기 = 읽는 순서와 상관없음 */
        free(p);
    }
    closedir(d);
    return h;
}

static const char *WASM_SRC[] = {
    "lex",     "parse", "cgen",   "cfn_none", "check",       "value",  "builtins", "store",    "page",
    "terra",   "cave",  "assets", "jpoly",    "rec",         "run",    "main",     "gfx",      "peer",
    "locmitt", "clip",  "alert",  "comp",     "pad",         "textin", "video",    "emu",      "oje",
    "render",  "audio", "py",     "js",       "vendor_impl", "wasm",   "wasm_sdl", "wasm_net", NULL};

static char *wasmOptCmd(void) {
    const char *e = getenv("JDH_WASM_OPT");
    if (e && *e) return xdup(e);
    char *h = homeDir();
    if (h) {
#ifdef _WIN32
        char *p = fmtdup("%s\\toolchain\\binaryen\\bin\\wasm-opt.exe", h);
#else
        char *p = fmtdup("%s/toolchain/binaryen/bin/wasm-opt", h);
#endif
        if (isFile(p)) {
            char *q = fmtdup("\"%s\"", p);
            free(p);
            return q;
        }
        free(p);
    }
    return xdup("wasm-opt");
}

/* wasm 의 디버그 정보 (.debug_* 사용자 정의 부분) 를 잘라 냄 — 이름 (name) 은 남김 · Windows 의 wasm-opt 는 zig libc
 * 의 DWARF 5 를 읽다 멈춤 */
static void wasmStripDebug(const char *path) {
    size_t n;
    unsigned char *b = readAll(path, &n);
    if (!b || n < 8) {
        free(b);
        return;
    }
    unsigned char *o = xalloc(n);
    size_t on = 8, i = 8;
    memcpy(o, b, 8);
#define LEB(v_, p_) \
    do { \
        uint32_t r_ = 0; \
        int s_ = 0; \
        unsigned char c_; \
        do { \
            if ((p_) >= n) goto bad; \
            c_ = b[(p_)++]; \
            r_ |= (uint32_t)(c_ & 0x7f) << s_; \
            s_ += 7; \
        } while (c_ & 0x80); \
        (v_) = r_; \
    } while (0)
    while (i < n) {
        size_t st = i;
        unsigned char sid = b[i++];
        uint32_t len;
        LEB(len, i);
        size_t end = i + len;
        if (end > n) goto bad;
        if (sid == 0) {
            size_t k = i;
            uint32_t nl;
            LEB(nl, k);
            if (k + nl <= end && nl >= 6 && !memcmp(b + k, ".debug", 6)) {
                i = end;
                continue;
            }
        }
        memcpy(o + on, b + st, end - st);
        on += end - st;
        i = end;
    }
#undef LEB
    writeAll(path, o, on);
bad:
    free(b);
    free(o);
}

/* 미리 만든 엔진 (SDK 의 wasm/jbw.wasm) */
static char *madeWasm(const char *sdk) {
    const char *e = getenv("JDH_WASM");
    char *w = e && *e ? xdup(e) : fmtdup("%s/wasm/jbw.wasm", sdk);
    if (!isFile(w)) die("게임 엔진 (wasm) 이 없습니다: %s — JDH 를 다시 설치해 주세요", w);
    return w;
}

/* 컴파일된 함수를 넣은 엔진을 만들지 못함 → 까닭을 보이고 미리 만든 엔진으로 (모두 실행기가 해석 · --interp 와 같음) */
static char *wasmFall(const char *sdk, const char *what, int rc) {
    printf("  ⚠ 게임 엔진을 다시 컴파일하지 못했습니다 (%s · 끝난 코드 %d · 까닭은 위의 줄) — 미리 만든 엔진으로 만듭니다 "
           "(게임은 그대로 돌고, 계산이 많은 코드만 조금 느릴 수 있습니다)\n",
           what, rc);
    return madeWasm(sdk);
}

static char *gameWasm(const char *pd) {
    char *sdk = sdkDir();
    if (!sdk) die("jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
    int nj;
    char **jbx = jbxUsed(pd, &nj);
    for (int li = 0; li < nj; li++) {
        char *full = fmtdup("%s/%s", pd, jbx[li]);
        free(jbx[li]);
        jbx[li] = full;
    }
    {
        int ns;
        SrcLib *sl = srcLibs(pd, &ns, 0); /* C · C++ 하위 언어 (C# 은 EXE 에서만 — srcLibs 가 거부) */
        for (int k = 0; k < ns; k++) {
            jbx = realloc(jbx, sizeof(char *) * (nj + 1));
            jbx[nj++] = xdup(sl[k].jbx);
        }
    }
    char *cfn = NULL; /* 컴파일러 1단계: 값 함수를 C 로 바꿔 엔진과 같이 (jdh build exe 와 같음 · --interp = 끔) */
    if (!CFN_OFF && nonJbMain(pd, NULL) == NULL) {
        cfn = cfnPrep(pd);
    }
    if (!nj && !cfn) return madeWasm(sdk); /* 라이브러리 · 컴파일된 함수 없음 */
    const char *rte = getenv("JDH_RUNTIME");
    char *rt = rte && *rte ? xdup(rte) : fmtdup("%s/runtime", sdk), *rtsrc = fmtdup("%s/src", rt),
         *sdlw = fmtdup("%s/wasm/sdl", rt);
    if (!isDir(rtsrc) || !isDir(sdlw))
        die("실행기 소스가 없습니다: %s — JDH 를 다시 설치해 주세요", isDir(rtsrc) ? sdlw : rtsrc);
    char *bd = fmtdup("%s/build/jdh/wasm", pd);
    mkdirs(bd);
    char *out = fmtdup("%s/game.wasm", bd), *kp = fmtdup("%s.key", out);
    char *key = fmtdup("jdh %s\nsdk %s\nwasm\n", JDH_VERSION, sdk);
    if (cfn) key = catf(key, "cfn %08x\n", cfnHash(cfn));
    for (int li = 0; li < nj; li++) {
        struct stat st;
        if (!stat(jbx[li], &st))
            key = catf(key, "%s %lld %lld\n", jbx[li], (long long)st.st_size, (long long)st.st_mtime);
    }
    /* 실행기 소스가 바뀌면 다시 컴파일 (예전: 판 번호 · 라이브러리만 봐서 고친 엔진이 HTML 에 안 들어감) */
    key = catf(key, "rt %08x\n", srcTreeHash(rtsrc, 0));
    {
        size_t kl = 0;
        unsigned char *kb = isFile(kp) && isFile(out) ? readAll(kp, &kl) : NULL;
        if (kb && kl == strlen(key) && !memcmp(kb, key, kl)) {
            free(kb);
            printf("  게임 엔진 (wasm): 라이브러리가 그대로라 다시 컴파일하지 않음\n");
            return out;
        }
        free(kb);
    }
    char **objsrc;
    int *objlib, nobj;
    char *genp = genExtTable(bd, jbx, nj, &objsrc, &objlib, &nobj);
    char *zig = zigCmd(), *opt = wasmOptCmd();
    const char *tg = "-target wasm32-wasi";
    printf("  게임 엔진 (wasm) 을 라이브러리와 같이 컴파일합니다 (처음에는 1분쯤 걸릴 수 있습니다)…\n");
    char *objs = xdup("");
    int anyCpp = 0;
    for (int q = 0; q < nobj; q++) {
        int cpp = endsWith(objsrc[q], ".cpp");
        anyCpp |= cpp;
        char *o = fmtdup("%s/x%d_%d.o", bd, objlib[q], q);
        char *cmd = fmtdup("%s %s %s -O2 -g0 -c -w%s -DJDH_IN_ENGINE -DJDH_LIB=x%d -I\"%s\" -o \"%s\" \"%s\"", zig,
                           cpp ? "c++" : "cc", tg, cpp ? " -fno-exceptions" : "", objlib[q], sdk, o, objsrc[q]);
        if (run(cmd)) die("라이브러리의 C 구현을 컴파일하지 못했습니다: %s", objsrc[q]);
        objs = catf(objs, " \"%s\"", o);
        free(cmd);
        free(o);
    }
    if (cfn) printf("  컴파일된 값 함수를 같이 넣습니다 (%s)\n", cfn);
    for (int q = 0; WASM_SRC[q]; q++) {
        char *o = fmtdup("%s/rt_%s.o", bd, WASM_SRC[q]);
        char *sp = cfn && !strcmp(WASM_SRC[q], "cfn_none") ? xdup(cfn) : fmtdup("%s/%s.c", rtsrc, WASM_SRC[q]);
        char *cmd =
            fmtdup("%s cc %s -O2 -g0 -c -w -DJB_WASM -I\"%s\" -I\"%s/vendor\" -I\"%s\" -I\"%s\" -o \"%s\" \"%s\"", zig,
                   tg, sdlw, rt, rtsrc, sdk, o, sp);
        free(sp);
        int rc = run(cmd);
        if (rc && nj) die("게임 엔진 소스를 컴파일하지 못했습니다: %s.c (끝난 코드 %d)", WASM_SRC[q], rc);
        if (rc) return wasmFall(sdk, WASM_SRC[q], rc);
        objs = catf(objs, " \"%s\"", o);
        free(cmd);
        free(o);
    }
    {
        char *o = fmtdup("%s/ext_gen.o", bd),
             *cmd = fmtdup("%s cc %s -O2 -g0 -c -w -I\"%s\" -I\"%s\" -o \"%s\" \"%s\"", zig, tg, rtsrc, sdk, o, genp);
        if (run(cmd)) die("라이브러리 표를 컴파일하지 못했습니다");
        objs = catf(objs, " \"%s\"", o);
        free(cmd);
        free(o);
    }
    char *raw = fmtdup("%s/game0.wasm", bd);
    char *cmd = fmtdup("%s %s %s -O2 -mexec-model=reactor -Wl,--export=__stack_pointer -o \"%s\"%s", zig,
                       anyCpp ? "c++" : "cc", tg, raw, objs);
    int lr = run(cmd);
    if (lr && nj) die("게임 엔진 (wasm) 을 링크하지 못했습니다 (끝난 코드 %d)", lr);
    if (lr) return wasmFall(sdk, "링크", lr);
    free(cmd);
    wasmStripDebug(raw);
    cmd = fmtdup("%s \"%s\" -O2 --enable-bulk-memory --enable-bulk-memory-opt --enable-sign-ext "
                 "--enable-mutable-globals --enable-nontrapping-float-to-int --enable-multivalue "
                 "--enable-reference-types --asyncify --pass-arg=asyncify-imports@jbw.yield "
                 "--pass-arg=asyncify-ignore-indirect --pass-arg=asyncify-removelist@ev,evn,binNum,chkd,dco -o \"%s\"",
                 opt, raw, out);
    remove(out);
    lr = run(cmd);
    if ((lr || !isFile(out)) && !nj) return wasmFall(sdk, "wasm-opt", lr);
    if (lr || !isFile(out))
        die("wasm-opt 를 돌리지 못했습니다 (%s) — JDH 를 다시 설치하거나 JDH_WASM_OPT 를 확인하십시오", opt);
    writeAll(kp, key, strlen(key));
    return out;
}

static Sb gameHtml(const char *pd, const char *lang, const char *ram, int *nfOut, int *netOut, int *grantOut) {
    char *sdk = sdkDir();
    if (!sdk) die("jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
    /* Use python: 모듈 (Use 한 .py + import 하는 것) · lib/site/ 만 넣고 Pyodide (sdk/html/jbpy.js · 오프라인) 를
     * 틀에 같이 */
    char *pyjs = NULL;
    size_t pyl = 0;
    if (codeUsesPython(pd)) {
        pyModules(pd, &PY_MODS);
        KEEP_PY = 1;
        const char *pe = getenv("JDH_PYODIDE_JS");
        char *pp = pe && *pe ? xdup(pe) : fmtdup("%s/html/jbpy.js", sdk);
        pyjs = (char *)readAll(pp, &pyl);
        if (!pyjs) die("Use python — HTML · APK 용 파이썬 (Pyodide) 이 없습니다: %s — JDH 를 다시 설치해 주세요", pp);
        printf("  Use python — 모듈 %d 개 + Pyodide (파이썬 %.1f MB) 를 넣습니다 · C 확장 꾸러미는 EXE 에서만\n",
               PY_MODS.n, pyl / 1048576.0);
        for (int i = 0; i < PY_MODS.n; i++) printf("    · %s\n", PY_MODS.path[i]);
        free(pp);
    }
    if (!lang) lang = uiLang();
    const char *te = getenv("JDH_HTML_TEMPLATE"); /* 시험용: 틀 파일 */
    char *tp = te && *te ? xdup(te) : fmtdup("%s/html/game.html", sdk); /* C 엔진 wasm 의 틀 (runtime/wasm/game.html) */
    if (!isFile(tp)) {
        free(tp);
        tp = fmtdup("%s/html/game-%s.html", sdk, lang);
    } /* 예전 틀 (웹 엔진) */
    if (!isFile(tp)) {
        free(tp);
        tp = fmtdup("%s/html/game-ko.html", sdk);
    }
    size_t tl;
    unsigned char *tpl = readAll(tp, &tl);
    if (!tpl) die("HTML 틀이 없습니다: %s — JDH 를 다시 설치해 주세요", tp);
    /* C 엔진 틀: 라이브러리는 엔진에 같이 컴파일 (.jbx 를 파일로 넣지 않음 · EXE 와 같음) */
    int cw = strstr((char *)tpl, "/*__JBW_WASM__*/") != NULL;
    /* 파일들 */
    PList pl = {NULL, 0};
    projScan(pd, "", &pl);
    Sb grant = {0}, net = {0};
    int nj;
    char **jl = jbxUsed(pd, &nj);
    /* C · C++ 하위 언어: 구운 것을 lib/<id>.jbx 자리로 (웹이 같은 스레드의 wasm 으로 돌림) */
    {
        int ns;
        SrcLib *sl = srcLibs(pd, &ns, 0);
        for (int k = 0; k < ns && !cw; k++) {
            unsigned char *raw;
            size_t rl;
            JV *j = jbxManifest(sl[k].jbx, &raw, &rl);
            (void)j;
            char *rel = fmtdup("lib/%s.jbx", sl[k].id), *dst = fmtdup("%s/build/jdh/src/%s.jbx", pd, sl[k].id);
            (void)dst;
            pl.path = realloc(pl.path, sizeof(char *) * (pl.n + 1));
            pl.path[pl.n++] = rel;
            /* 내 코드라 파일 읽기 · 네트워크를 허락한 것으로 */
            if (grant.n) sbStr(&grant, ",");
            jsonStr(&grant, sl[k].id, strlen(sl[k].id));
            if (net.n) sbStr(&net, ",");
            jsonStr(&net, sl[k].id, strlen(sl[k].id));
            SRCMAP = realloc(SRCMAP, sizeof(char *) * 2 * (NSRCMAP + 1));
            SRCMAP[2 * NSRCMAP] = xdup(rel);
            SRCMAP[2 * NSRCMAP + 1] = xdup(sl[k].jbx);
            NSRCMAP++;
        }
    }
    for (int q0 = 0; q0 < nj; q0++) {
        if (!cw) {
            pl.path = realloc(pl.path, sizeof(char *) * (pl.n + 1));
            pl.path[pl.n++] = xdup(jl[q0]);
        }
        char *jp = fmtdup("%s/%s", pd, jl[q0]);
        unsigned char *raw;
        size_t rl;
        JV *j = jbxManifest(jp, &raw, &rl);
        const char *id = jgets(j, "id");
        JV *pm = jget(j, "permissions");
        int gf = 0; /* files.read · files.write 는 같은 파일 허락 (한 번만) */
        if (id && pm && pm->k == J_ARR)
            for (int q = 0; q < pm->n; q++)
                if (pm->items[q]->k == J_STR) {
                    if (!gf &&
                        (!strcmp(pm->items[q]->str, "files.read") || !strcmp(pm->items[q]->str, "files.write"))) {
                        gf = 1;
                        if (grant.n) sbStr(&grant, ",");
                        jsonStr(&grant, id, strlen(id));
                    }
                    if (!strcmp(pm->items[q]->str, "network")) {
                        if (net.n) sbStr(&net, ",");
                        jsonStr(&net, id, strlen(id));
                    }
                }
        free(jp);
    }
    qsort(pl.path, pl.n, sizeof(char *), cmpStr);
    char *name = projField(pd, "name"), *mainf = projField(pd, "main");
    Sb js = {0};
    sbStr(&js, "{\"name\":");
    jsonStr(&js, name ? name : "", name ? strlen(name) : 0);
    sbStr(&js, ",\"main\":");
    jsonStr(&js, mainf ? mainf : "main.jb", strlen(mainf ? mainf : "main.jb"));
    sbStr(&js, ",\"files\":{");
    int nf = 0;
    for (int i = 0; i < pl.n; i++) {
        /* run.bat · run.sh · 만든 HTML 등은 넣지 않음 */
        if (endsWith(pl.path[i], ".bat") || endsWith(pl.path[i], ".sh") || endsWith(pl.path[i], ".html")) continue;
        /* C 엔진: 라이브러리는 엔진 안에 */
        if (cw && (endsWith(pl.path[i], ".jbx") || !strncmp(pl.path[i], "build/", 6))) continue;
        char *fp = fmtdup("%s/%s", pd, pl.path[i]);
        /* C · C++ 하위 언어를 구운 것 */
        for (int k = 0; k < NSRCMAP; k++)
            if (!strcmp(SRCMAP[2 * k], pl.path[i])) {
                free(fp);
                fp = xdup(SRCMAP[2 * k + 1]);
            }
        size_t len;
        unsigned char *b = readAll(fp, &len);
        free(fp);
        if (!b) continue;
        if (nf++) sbStr(&js, ",");
        jsonStr(&js, pl.path[i], strlen(pl.path[i]));
        sbStr(&js, ":");
        if (!binExt(pl.path[i]) && utf8Text(b, len)) { /* 글자 파일 (줄 끝 \r\n → \n) */
            size_t o = 0;
            for (size_t q = 0; q < len; q++)
                if (!(b[q] == '\r' && q + 1 < len && b[q + 1] == '\n')) b[o++] = b[q];
            jsonStr(&js, (const char *)b, o);
        } else {
            char *e64 = b64(b, len);
            sbStr(&js, "\"data:");
            sbStr(&js, mimeOf(pl.path[i]));
            sbStr(&js, ";base64,");
            sbStr(&js, e64);
            sbStr(&js, "\"");
            free(e64);
        }
        free(b);
    }
    sbStr(&js, "}");
    if (grant.n) {
        sbStr(&js, ",\"extGrant\":[");
        sbStr(&js, grant.s);
        sbStr(&js, "]");
    }
    if (net.n) {
        sbStr(&js, ",\"extNet\":[");
        sbStr(&js, net.s);
        sbStr(&js, "]");
    }
    sbStr(&js, "}");
    /* 틀에 넣기 */
    const char *mk = "/*__JB_PROJECT__*/";
    char *t = (char *)tpl;
    char *at = strstr(t, mk);
    if (!at) die("HTML 틀이 올바르지 않습니다 (%s) — JDH 를 다시 설치해 주세요", tp);
    Sb esc = {0};
    const char *nm = name ? name : "Jawbreaker";
    for (const char *q = nm; *q; q++) {
        if (*q == '<') sbStr(&esc, "&lt;");
        else if (*q == '>') sbStr(&esc, "&gt;");
        else if (*q == '&') sbStr(&esc, "&amp;");
        else if (*q == '"') sbStr(&esc, "&quot;");
        else sbPut(&esc, q, 1);
    }
    Sb html = {0};
    *at = 0;
    char *rest = at + strlen(mk);
    char *ti = strstr(t, "__JB_TITLE__");
    if (ti) {
        *ti = 0;
        sbStr(&html, t);
        sbStr(&html, esc.s ? esc.s : "");
        sbStr(&html, ti + 12);
    } else sbStr(&html, t);
    sbStr(&html, js.s);
    /* 램 한도 (설정) — 틀은 JBMEM.set("auto"); */
    const char *rm = "JBMEM.set(\"auto\");";
    char *ra = ram ? strstr(rest, rm) : NULL;
    if (ra) {
        int ok = !strcmp(ram, "auto");
        for (const char *q = ram; *q && !ok; q++)
            if (!isdigit((unsigned char)*q)) break;
            else if (!q[1]) ok = 1;
        if (!ok) die("--ram 은 auto 또는 MB 수 (0 = 무제한) 입니다: %s", ram);
        *ra = 0;
        sbStr(&html, rest);
        sbStr(&html, "JBMEM.set(");
        sbStr(&html, strcmp(ram, "auto") ? ram : "\"auto\"");
        sbStr(&html, ");");
        sbStr(&html, ra + strlen(rm));
    } else sbStr(&html, rest);
    if (cw) { /* 엔진 (wasm) 을 base64 로 */
        char *wp = gameWasm(pd);
        size_t wl;
        unsigned char *wb = readAll(wp, &wl);
        if (!wb) die("게임 엔진 (wasm) 을 읽을 수 없습니다: %s", wp);
        char *w64 = b64(wb, wl);
        free(wb);
        char *at2 = strstr(html.s, "/*__JBW_WASM__*/");
        if (at2) {
            Sb h2 = {0};
            *at2 = 0;
            sbStr(&h2, html.s);
            sbStr(&h2, w64);
            sbStr(&h2, at2 + strlen("/*__JBW_WASM__*/"));
            free(html.s);
            html = h2;
        }
        free(w64);
    }
    if (pyjs) {
        char *at3 = strstr(html.s, "/*__JB_PY__*/");
        if (!at3 || !cw) die("HTML 틀에 파이썬 자리가 없습니다 (%s) — JDH 를 다시 설치해 주세요", tp);
        Sb h3 = {0};
        *at3 = 0;
        sbStr(&h3, html.s);
        sbPut(&h3, pyjs, pyl);
        sbStr(&h3, at3 + strlen("/*__JB_PY__*/"));
        free(html.s);
        html = h3;
        free(pyjs);
    }
    if (nfOut) *nfOut = nf;
    if (netOut) *netOut = net.n > 0;
    if (grantOut) *grantOut = grant.n > 0;
    { /* 프로젝트 아이콘 (icon.png · Dev. 의 「프로젝트 아이콘」) → 파비콘 */
        /* project.jbs 의 icon = … (PNG · ICO) · 없으면 icon.png */
        size_t il;
        int ipng;
        char *ifrom = NULL;
        unsigned char *ib = projIcon(pd, 2, &il, &ipng, &ifrom);
        free(ifrom);
        char *tc = ib ? strstr(html.s, "</title>") : NULL;
        if (tc) {
            char *e64 = b64(ib, il);
            Sb h4 = {0};
            tc += 8;
            char keep = *tc;
            *tc = 0;
            sbStr(&h4, html.s);
            *tc = keep;
            sbStr(&h4, ipng ? "<link rel=\"icon\" type=\"image/png\" href=\"data:image/png;base64,"
                            : "<link rel=\"icon\" type=\"image/x-icon\" href=\"data:image/x-icon;base64,");
            sbStr(&h4, e64);
            sbStr(&h4, "\">");
            sbStr(&h4, tc);
            free(html.s);
            html = h4;
            free(e64);
        }
        free(ib);
    }
    free(tpl);
    free(js.s);
    free(esc.s);
    free(grant.s);
    free(net.s);
    return html;
}

static int cmdBuildHtml(const char *projArg, const char *outArg, const char *lang, const char *ram) {
    const char *pd = projDir(projArg);
    int nf, net, grant;
    Sb html = gameHtml(pd, lang, ram, &nf, &net, &grant);
    char *out = outArg ? xdup(outArg) : fmtdup("%s/%s.html", pd, projName(pd));
    writeAll(out, html.s, html.n);
    printf("✔ 만들었습니다: %s (%.1f MB · 파일 %d개%s)\n  브라우저로 열면 바로 실행됩니다\n", out, html.n / 1048576.0,
           nf, grant || net ? " · 라이브러리 권한은 선언한 대로" : "");
    return 0;
}
