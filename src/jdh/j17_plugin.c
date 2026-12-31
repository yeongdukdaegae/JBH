/* j17_plugin.c — jdh plugin · jdh safe
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= jdh plugin — JawBreaker Dev. 플러그인 (C 로 만든 DLL · sdk/jdh_plugin.h) =================
 *   new <이름> = 이름/이름.c · build <폴더> [--windows | --linux | --mac | --all] = 폴더/<폴더 이름>.dll (zig ·
 *     x86_64-windows-gnu · -shared) · .so (리눅스 · cc 또는 zig · -fPIC · 0.10.1)
 *   기본 = 지금 OS 용 · install <dll | so> = 플러그인 폴더에 복사 · list */
#include "../jbp.h"
#ifdef __APPLE__
int removexattr(const char *path, const char *name, int options); /* <sys/xattr.h> (교차 컴파일 도구에 없을 때도) */
#endif
#define JDH_PLUGIN_API_NOW 2 /* = sdk/jdh_plugin.h 의 JDH_PLUGIN_API */

static int jbpPutDisk(void *ud, const char *rel, const uint8_t *d, size_t len) {
    char *p = fmtdup("%s/%s", (const char *)ud, rel);
    if (!d) {
        mkdirs(p);
        free(p);
        return 0;
    }
    char *sl = strrchr(p, '/');
    if (sl) {
        *sl = 0;
        mkdirs(p);
        *sl = '/';
    }
    FILE *f = fopen(p, "wb");
    int bad = !f || (len && fwrite(d, 1, len, f) != len);
    if (f) fclose(f);
#ifdef __APPLE__
    /* 맥: 인터넷에서 받은 .jbp 의 격리 표시가 풀린 파일에 남지 않게 (.dylib 를 불러오도록) */
    removexattr(p, "com.apple.quarantine", 0);
#endif
    free(p);
    return bad;
}

static void packWalk(JbpOut *o, const char *root, const char *rel, int *n) {
    char *dir = *rel ? fmtdup("%s/%s", root, rel) : xdup(root);
    DIR *d = opendir(dir);
    struct dirent *e;
    if (d) {
        while ((e = readdir(d))) {
            const char *nm = e->d_name;
            /* 소스 · 빌드 부산물 (.pdb · 가져오기 .lib) 은 뺌 */
            if (nm[0] == '.' || endsWith(nm, ".c") || endsWith(nm, ".cpp") || endsWith(nm, ".cc") ||
                endsWith(nm, ".cxx") || endsWith(nm, ".h") || endsWith(nm, ".hpp") || endsWith(nm, ".hh") ||
                endsWith(nm, ".o") || endsWith(nm, ".jbp") || endsWith(nm, ".pdb") || endsWith(nm, ".lib"))
                continue;
            char *r = *rel ? fmtdup("%s/%s", rel, nm) : xdup(nm), *full = fmtdup("%s/%s", root, r);
            if (isDir(full)) packWalk(o, root, r, n);
            else {
                size_t k;
                unsigned char *b = readAll(full, &k);
                if (b) {
                    jbpAdd(o, r, b, k);
                    free(b);
                    (*n)++;
                }
            }
            free(r);
            free(full);
        }
        closedir(d);
    }
    free(dir);
}

static char *plugDir(void) {
    char *d = cfgDir(), *p = fmtdup("%s/plugins", d);
    free(d);
    return p;
}

/* jdh plugin build: 폴더와 그 하위 폴더의 .c · .cpp 를 모두 모음 (점으로 시작하는 폴더 · 이름은 건너뜀 · 깊이 16 까지) */
static void plSrcs(const char *d, int depth, char **srcs, int *nc, int *ncpp) {
    DIR *dd = opendir(d);
    struct dirent *e;
    if (!dd) return;
    while ((e = readdir(dd))) {
        if (e->d_name[0] == '.') continue;
        char *f = fmtdup("%s/%s", d, e->d_name);
        if (isDir(f)) {
            if (depth < 16) plSrcs(f, depth + 1, srcs, nc, ncpp);
            free(f);
            continue;
        }
        const char *x = strrchr(e->d_name, '.');
        int isC = x && !strcmp(x, ".c"), isCpp = x && (!strcmp(x, ".cpp") || !strcmp(x, ".cc") || !strcmp(x, ".cxx"));
        if (isC || isCpp) {
            *srcs = catf(*srcs, " -x %s \"%s\"", isC ? "c" : "c++", f);
            (*nc)++;
            *ncpp += isCpp;
        }
        free(f);
    }
    closedir(dd);
}

static void plJsonAdd(const char *d, const char *key, const char *nm,
                      const char *ext) { /* plugin.json 에 "so" · "dylib" 가 없으면 "dll" 줄 뒤에 넣음 */
    char *jp = fmtdup("%s/plugin.json", d), *k = fmtdup("\"%s\"", key);
    unsigned char *js = isFile(jp) ? readAll(jp, NULL) : NULL;
    if (js && !strstr((char *)js, k)) {
        char *q = strstr((char *)js, "\"dll\"");
        if (!q) q = strstr((char *)js, "\"so\"");
        char *e = q ? strchr(q, '\n') : NULL;
        if (e) {
            size_t at = (size_t)(e - (char *)js);
            char *nj = fmtdup("%.*s\n    \"%s\": \"%s%s\"%s", (int)at, (char *)js, key, nm, ext, e);
            char *c = nj + at;
            while (c > nj && (c[-1] == ' ' || c[-1] == '\r')) c--;
            if (c > nj && c[-1] != ',') {
                memmove(c + 1, c, strlen(c) + 1);
                *c = ',';
            }
            writeAll(jp, (unsigned char *)nj, strlen(nj));
            printf("  plugin.json 에 \"%s\": \"%s%s\" 를 넣었습니다\n", key, nm, ext);
            free(nj);
        }
    }
    free(js);
    free(jp);
    free(k);
}

static int cmdPlugin(int argc, char **argv) {
    const char *b = argc > 2 ? argv[2] : NULL;
    if (b && !strcmp(b, "new")) {
        if (argc < 4) die("이름이 필요합니다: jdh plugin new <이름> [--cpp]");
        int cpp = 0;
        const char *nm = NULL;
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "--cpp")) cpp = 1;
            else if (!nm) nm = argv[i];
        }
        if (!nm) die("이름이 필요합니다: jdh plugin new <이름> [--cpp]");
        for (const char *q = nm; *q; q++)
            if (!isalnum((unsigned char)*q) && *q != '_' && *q != '-')
                die("플러그인 이름은 영문 · 숫자 · _ · - 만 씁니다: %s", nm);
        if (isDir(nm)) die("이미 있는 폴더입니다: %s", nm);
        mkdirs(nm);
        char *c = fmtdup("%s/%s.%s", nm, nm, cpp ? "cpp" : "c");
        char *src = fmtdup(
            "/* %s — JawBreaker Dev. 플러그인 · 표준 API = API II (JDH_PLUGIN_API 2)\n"
            " *   jdh plugin build %s → %s/%s.dll · jdh plugin pack %s → .jbp (배포) "
            "· jdh plugin install %s.jbp · 설정 「중요 설정」 에서 켜고 「저장 및 재시작」\n"
            " *   헤더 jdh_plugin.h = JDH 설치 폴더의 sdk (jdh plugin build 가 찾아 줌) — 에디터는 바꿀 수 있지만 컴파일러는 바꾸지 못함\n"
            " *   보이는 글은 lang/<언어>.json 에 (ko · en · ja · zh-CN · zh-TW · {\"키\": \"글\"}) — 코드에는 키만 · T(L\"키\") · 없는 언어는 en → ko → 키 */\n"
            "#include \"jdh_plugin.h\"\n"
            "static const JdhHost *H;\n"
            "static const wchar_t *T(const wchar_t *key) { return jdhTr(H, L\"%s\", key, key); }\n"
            "%s"
            "static void hello(void *ud) { (void)ud; H->replace(L\"print(\\\"%s\\\");\"); }\n"
            "JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {\n"
            "    if (h->api < 2) return 0;   /* API II (0.9.3) */\n"
            "    H = h;\n"
            "    h->command(T(L\"MENU\"), L\"Ctrl+Alt+H\", hello, NULL);\n"
            "    h->button(L\"✦\", T(L\"BUTTON\"), hello, NULL);   /* 도구 막대 단추 (API II) */\n"
            "    h->log(T(L\"LOADED\"));\n"
            "    return 1;\n"
            "}\n"
            "JDH_PLUGIN void jdh_plugin_stop(void) {}\n",
            nm, nm, nm, nm, nm, nm, nm,
            cpp ? "/* C++: 같은 헤더 (JDH_PLUGIN = extern \"C\") · zig c++ 로 링크 · 예외는 Dev. 로 넘기지 말 것 (콜백 안에서 try / catch) */\n"
                : "",
            nm);
        writeAll(c, (unsigned char *)src, strlen(src));
        { /* 언어 파일 — 두 언어만 만들어 둠 · 다른 언어는 같은 키로 파일을 더 넣으면 됨 */
            char *ld = fmtdup("%s/lang", nm);
            mkdirs(ld);
            char *ko = fmtdup(
                "{\n  \"MENU\": \"%s: 인사 넣기\",\n  \"BUTTON\": \"인사 넣기\",\n  \"LOADED\": \"[%s] 불러왔습니다\"\n}\n",
                nm, nm);
            char *en = fmtdup(
                "{\n  \"MENU\": \"%s: insert greeting\",\n  \"BUTTON\": \"Insert greeting\",\n  \"LOADED\": \"[%s] loaded\"\n}\n",
                nm, nm);
            char *kp = fmtdup("%s/ko.json", ld), *ep = fmtdup("%s/en.json", ld);
            writeAll(kp, (unsigned char *)ko, strlen(ko));
            writeAll(ep, (unsigned char *)en, strlen(en));
            free(ko);
            free(en);
            free(kp);
            free(ep);
            free(ld);
        }
        char *
            jp = fmtdup("%s/plugin.json", nm),
           *js = fmtdup(
               "{\n    \"id\": \"%s\",\n    \"name\": \"%s\",\n    \"version\": \"1.0\",\n    \"author\": \"\",\n    \"description\": \"\",\n "
               "   \"api\": %d,\n    \"jdhMin\": \"%s\",\n    \"dll\": \"%s.dll\",\n    \"so\": \"%s.so\",\n    \"dylib\": \"%s.dylib\"\n}\n",
               nm, nm, JDH_PLUGIN_API_NOW, JDH_VERSION, nm, nm, nm);
        writeAll(jp, (unsigned char *)js, strlen(js));
        printf("✔ 만들었습니다: %s · %s\n  다음: jdh plugin build %s → jdh plugin pack %s (배포용 .jbp)\n", c, jp, nm,
               nm);
        free(js);
        free(jp);
        free(src);
        free(c);
        return 0;
    }
    if (b && !strcmp(b, "build")) {
        const char *dir = argc > 3 ? argv[3] : ".";
        if (!isDir(dir)) die("폴더가 없습니다: %s", dir);
        char full[4096];
        const char *d = dir;
#ifdef _WIN32
        if (_fullpath(full, dir, sizeof full)) d = full;
#else
        if (realpath(dir, full)) d = full;
#endif
        const char *nm = baseName(d);
        if (!*nm) die("폴더 이름을 알 수 없습니다: %s", dir);
        int tWin = 0, tLin = 0, tMac = 0;
        for (int i = 4; i < argc; i++) {
            if (!strcmp(argv[i], "--windows")) tWin = 1;
            else if (!strcmp(argv[i], "--linux")) tLin = 1;
            else if (!strcmp(argv[i], "--mac")) tMac = 1;
            else if (!strcmp(argv[i], "--all")) tWin = tLin = tMac = 1;
        }
#ifdef _WIN32
        if (!tWin && !tLin && !tMac) tWin = 1;
#elif defined(__APPLE__)
        if (!tWin && !tLin && !tMac) tMac = 1;
#else
        if (!tWin && !tLin && !tMac) tLin = 1; /* 리눅스에서는 리눅스 Dev. 용 .so */
#endif
        char *sdk = sdkDir(), *zig = zigCmd();
        /* 하위 폴더까지 (점으로 시작하는 폴더 제외) */
        char *srcs = strdup("");
        int nc = 0, ncpp = 0;
        plSrcs(d, 0, &srcs, &nc, &ncpp);
        if (!nc) die("%s 에 .c · .cpp 파일이 없습니다", dir);
        printf("  플러그인 빌드: %s (소스 %d개%s)\n", nm, nc, ncpp ? " · C++" : "");
        /* C · C++ 공용: C++ 파일이 하나라도 있으면 zig c++ 로 링크 (libc++ 를 DLL 안에) · 파일마다 -x c / -x c++ 라
         * .c 는 C 로 컴파일됨 */
        if (tWin) {
            char *out = fmtdup("%s/%s.dll", d, nm);
            char *cmd = fmtdup("%s %s -target x86_64-windows-gnu -shared -O2 -I \"%s\" -o \"%s\"%s", zig,
                               ncpp ? "c++" : "cc", sdk, out, srcs);
            cmd = catf(cmd, " -x none");
            cmd = catf(cmd, " -luser32 -lgdi32 -lcomctl32 -lshell32 -lole32");
            if (run(cmd)) die("빌드하지 못했습니다 (위의 컴파일러 오류를 보십시오)");
            printf("✔ 만들었습니다: %s (Windows Dev.)\n", out);
            free(cmd);
            free(out);
        }
        if (tLin) { /* 리눅스 Dev.: 리눅스에서는 cc (없으면 zig) · Windows 에서는 zig 로 x86_64-linux-gnu */
            char *out = fmtdup("%s/%s.so", d, nm), *cmd;
#ifdef _WIN32
            int sysCc = 0;
#else
            int sysCc = system(ncpp ? "command -v c++ >/dev/null 2>&1" : "command -v cc >/dev/null 2>&1") == 0;
#endif
            if (sysCc)
                cmd = fmtdup("%s -shared -fPIC -O2 -I \"%s\" -o \"%s\"%s -x none", ncpp ? "c++" : "cc", sdk, out, srcs);
            else
                cmd = fmtdup("%s %s -target x86_64-linux-gnu -shared -fPIC -O2 -I \"%s\" -o \"%s\"%s -x none", zig,
                             ncpp ? "c++" : "cc", sdk, out, srcs);
            if (run(cmd)) die("빌드하지 못했습니다 (위의 컴파일러 오류를 보십시오)");
            printf("✔ 만들었습니다: %s (리눅스 Dev.)\n", out);
            free(cmd);
            free(out);
            plJsonAdd(d, "so", nm, ".so");
        }
        if (tMac) { /* 맥 Dev. 용 (미리): zig 로 arm64 (Apple Silicon) — zig 가 ad-hoc 서명을 넣음 */
            char *out = fmtdup("%s/%s.dylib", d, nm),
                 *cmd = fmtdup("%s %s -target aarch64-macos -shared -fPIC -O2 -I \"%s\" -o \"%s\"%s -x none", zig,
                               ncpp ? "c++" : "cc", sdk, out, srcs);
            if (run(cmd)) die("빌드하지 못했습니다 (위의 컴파일러 오류를 보십시오)");
            printf("✔ 만들었습니다: %s (맥 Dev. · arm64)\n", out);
            free(cmd);
            free(out);
            plJsonAdd(d, "dylib", nm, ".dylib");
        }
        printf(
            "  다음: jdh plugin pack \"%s\" (배포용 .jbp · 만든 OS 용 파일을 함께 담음) · jdh plugin install <.jbp>\n",
            dir);
        free(srcs);
        free(sdk);
        free(zig);
        return 0;
    }
    /* 폴더 → <id>.jbp (plugin.json · DLL · 그 밖의 파일 · 폴더 — 소스 · .o · .pdb · .lib 는 뺌) */
    if (b && !strcmp(b, "pack")) {
        const char *dir = argc > 3 && argv[3][0] != '-' ? argv[3] : ".";
        const char *out = NULL;
        for (int i = 3; i < argc - 1; i++)
            if (!strcmp(argv[i], "-o")) out = argv[i + 1];
        char *jp = fmtdup("%s/plugin.json", dir);
        if (!isFile(jp)) die("plugin.json 이 없습니다: %s (jdh plugin new 가 만들어 줍니다)", jp);
        unsigned char *js = readAll(jp, NULL);
        JbpInfo in;
        char err[300];
        if (jbpInfoParse((const char *)js, &in, err, sizeof err)) die("%s", err);
        char *dp = fmtdup("%s/%s", dir,
                          in.dll[0]  ? in.dll
                          : in.so[0] ? in.so
                                     : in.dylib),
             *sp = in.so[0] ? fmtdup("%s/%s", dir, in.so) : NULL,
             *yp = in.dylib[0] ? fmtdup("%s/%s", dir, in.dylib) : NULL;
        int hasD = in.dll[0] && isFile(dp), hasS = sp && isFile(sp), hasY = yp && isFile(yp);
        free(yp);
        if (!hasD && !hasS && !hasY) die("DLL · .so · .dylib 가 없습니다: %s (먼저 jdh plugin build %s)", dp, dir);
        if (in.dylib[0] && !hasY) printf("※ 맥용 .dylib 가 없습니다: jdh plugin build %s --mac\n", dir);
        if (in.dll[0] && !hasD)
            printf("※ Windows 용 DLL 이 없습니다 (리눅스 Dev. 에서만 돎): jdh plugin build %s --windows\n", dir);
        if (in.so[0] && !hasS)
            printf("※ 리눅스용 .so 가 없습니다 (Windows Dev. 에서만 돎): jdh plugin build %s --linux\n", dir);
        free(sp);
        JbpOut o;
        memset(&o, 0, sizeof o);
        int n = 0;
        packWalk(&o, dir, "", &n);
        size_t len;
        uint8_t *z = jbpEnd(&o, &len);
        char *op = out ? xdup(out) : fmtdup("%s.jbp", in.id);
        if (jbpCheck(z, len, &in, JDH_PLUGIN_API_NOW, err, sizeof err)) die("만든 묶음이 맞지 않습니다: %s", err);
        writeAll(op, z, len);
        printf("✔ 만들었습니다: %s (파일 %d개 · %zu 바이트 · id %s · %s %s)\n  설치: jdh plugin install %s\n", op, n,
               len, in.id, in.name, in.version, op);
        free(z);
        free(op);
        free(dp);
        free(js);
        free(jp);
        return 0;
    }
    /* .jbp = 묶음 → plugins/<id>/ */
    if (b && !strcmp(b, "install") && argc > 3 && strlen(argv[3]) > 4 &&
        !strcmp(argv[3] + strlen(argv[3]) - 4, ".jbp")) {
        const char *f = argv[3];
        int yes = 0;
        for (int i = 4; i < argc; i++)
            if (!strcmp(argv[i], "--yes")) yes = 1;
        size_t n;
        unsigned char *z = isFile(f) ? readAll(f, &n) : NULL;
        if (!z) die("파일이 없습니다: %s", f);
        JbpInfo in;
        char err[300];
        if (jbpCheck(z, n, &in, JDH_PLUGIN_API_NOW, err, sizeof err)) die("%s: %s", f, err);
        printf("플러그인: %s (%s)  버전 %s%s%s\n", in.name, in.id, in.version[0] ? in.version : "-",
               in.author[0] ? " · 만든 사람 " : "", in.author);
        if (in.desc[0]) printf("  %s\n", in.desc);
        if (in.jdhMin[0] || in.jdhMax[0]) printf("  지원하는 Dev. 판: %s ~ %s\n", in.jdhMin, in.jdhMax);
        if (jbpVerFit(&in, JDH_VERSION))
            printf("\n※ 이 플러그인은 이 판 (%s) 을 지원하지 않습니다 — 설치해도 Dev. 가 불러오지 않습니다\n",
                   JDH_VERSION);
        printf("\n" JBP_WARN_KO "\n");
        if (!yes) {
            char a[16];
            printf("설치하겠습니까? (y/n) ");
            fflush(stdout);
            if (!fgets(a, sizeof a, stdin) || (a[0] != 'y' && a[0] != 'Y')) {
                printf("설치하지 않았습니다\n");
                free(z);
                return 1;
            }
        }
        char *pd = plugDir(), *to = fmtdup("%s/%s", pd, in.id);
        mkdirs(pd);
        int up = isDir(to), staged = 0;
        if (up) rmTree(to);
        if (isDir(to)) { /* Dev. 가 불러와 DLL 이 잠김 → _new 에 받아 두고 Dev. 를 다시 열 때 바꿈 */
            char *nd = fmtdup("%s/_new", pd);
            mkdirs(nd);
            free(to);
            to = fmtdup("%s/_new/%s", pd, in.id);
            free(nd);
            if (isDir(to)) rmTree(to);
            staged = 1;
        }
        mkdirs(to);
        if (jbpExtract(z, n, jbpPutDisk, to, err, sizeof err)) die("%s", err);
        if (staged)
            printf("✔ 새 판을 받았습니다: %s\n  JawBreaker Dev. 가 쓰는 중이라 Dev. 를 다시 열면 바뀝니다\n", to);
#ifdef _WIN32
        else
            printf(
                "✔ %s: %s\n  JawBreaker Dev. 의 설정 → 기능 → 「중요 설정」 → 「플러그인 적용」 에서 켜면 다음에 열 때부터 불러옵니다 (이미 켜 둔 것은 그대로)\n",
                up ? "새 판으로 바꿨습니다" : "설치했습니다", to);
#else
        else
            printf(
                "✔ %s: %s\n  JawBreaker Dev. (리눅스) 의 설정 메뉴 → 「플러그인: %s」 를 켜면 다음에 열 때부터 불러옵니다 (이미 켜 둔 것은 그대로)%s\n",
                up ? "새 판으로 바꿨습니다" : "설치했습니다", to, in.name,
                in.so[0] ? "" : "\n※ 이 묶음에는 리눅스용 .so 가 없습니다 (Windows Dev. 전용)");
#endif
        free(to);
        free(pd);
        free(z);
        return 0;
    }
    if (b && !strcmp(b, "install")) {
        if (argc < 4) die("파일이 필요합니다: jdh plugin install <파일.jbp | 파일.dll | 파일.so>");
        const char *f = argv[3];
        size_t L = strlen(f);
        if (((L < 5 || strcmp(f + L - 4, ".dll")) && (L < 4 || strcmp(f + L - 3, ".so"))) || !isFile(f))
            die(".dll · .so 파일이 아닙니다: %s", f);
        char *pd = plugDir();
        mkdirs(pd);
        char *to = fmtdup("%s/%s", pd, baseName(f));
        copyFile(f, to);
        printf(
            "✔ 넣었습니다: %s\n  JawBreaker Dev. 의 설정 창 「중요 설정」 에서 켜면 다음에 열 때부터 불러옵니다 (격리 없음 — 믿을 수 있는 것만)\n",
            to);
        free(to);
        free(pd);
        return 0;
    }
    if (b && !strcmp(b, "list")) {
        char *pd = plugDir();
        printf("플러그인 폴더: %s\n", pd);
        int n = 0;
        DIR *dd = opendir(pd);
        struct dirent *e;
        if (dd) {
            while ((e = readdir(dd))) {
                size_t L = strlen(e->d_name);
                if ((L > 4 && !strcmp(e->d_name + L - 4, ".dll")) || (L > 3 && !strcmp(e->d_name + L - 3, ".so"))) {
                    printf("  %s\n", e->d_name);
                    n++;
                } else if (e->d_name[0] != '.' && e->d_name[0] != '_') {
                    char *jp = fmtdup("%s/%s/plugin.json", pd, e->d_name);
                    unsigned char *js = isFile(jp) ? readAll(jp, NULL) : NULL;
                    if (js) {
                        JbpInfo in;
                        char err[200];
                        if (!jbpInfoParse((const char *)js, &in, err, sizeof err))
                            printf("  %s/  — %s %s\n", e->d_name, in.name, in.version);
                        else printf("  %s/  ✖ %s\n", e->d_name, err);
                        n++;
                        free(js);
                    }
                    free(jp);
                }
            }
            closedir(dd);
        }
        if (!n) printf("  (없음)\n");
        free(pd);
        return 0;
    }
    die("jdh plugin new <이름> · build <폴더> [--windows | --linux | --mac | --all] · pack <폴더> [-o 파일.jbp] · "
        "install <파일.jbp | 파일.dll | 파일.so> [--yes] · list");
    return 2;
}

/* ================= jdh safe — 플러그인 안전 모드 (플러그인끼리 충돌해 Dev. 가 안 열릴 때) =================
 *   콘솔 메뉴: 목록 (켜짐 · 꺼짐) · 번호 = 켜기 / 끄기 · d 번호 = 지우기 · r = 전부 초기화 · e = 안전 모드로 Dev.
 *     열기 (--safe = 플러그인 없이) · q = 끝
 *   jdh safe open = 메뉴 없이 바로 안전 모드로 Dev. · 항목 = 플러그인 폴더의 *.dll · 하위 폴더 (.jbp 로 설치한 것) */
typedef struct {
    char name[256], parent[64];
    int dir, on;
} SafeItem; /* parent = plugin.json 의 부모 id (위계) */

static char *plugList(void) {
    char *pd = plugDir();
    char *sl = strrchr(pd, '\\');
    char *s2 = strrchr(pd, '/');
    if (s2 > sl) sl = s2;
    if (sl) *sl = 0;
    char *r = fmtdup("%s/plugins.txt", pd);
    free(pd);
    return r;
}

static int safeScan(SafeItem *it, int max) {
    char *pd = plugDir(), *lp = plugList();
    size_t ln = 0;
    unsigned char *lb = isFile(lp) ? readAll(lp, &ln) : NULL;
    char *list = lb ? (char *)lb : NULL;
    int n = 0;
    DIR *dd = opendir(pd);
    struct dirent *e;
    if (dd) {
        while ((e = readdir(dd)) && n < max) {
            if (e->d_name[0] == '.' || e->d_name[0] == '_') continue;
            char *p = fmtdup("%s/%s", pd, e->d_name);
            int isd = isDir(p);
            size_t L = strlen(e->d_name);
            free(p);
            if (!isd && (L < 5 || strcmp(e->d_name + L - 4, ".dll"))) continue;
            SafeItem *s = &it[n];
            snprintf(s->name, sizeof s->name, "%s", e->d_name);
            s->dir = isd;
            s->on = 0;
            s->parent[0] = 0;
            if (isd) {
                char *jp = fmtdup("%s/%s/plugin.json", pd, e->d_name);
                size_t jn = 0;
                unsigned char *js = isFile(jp) ? readAll(jp, &jn) : NULL;
                JbpInfo in;
                char er[200];
                if (js && !jbpInfoParse((const char *)js, &in, er, sizeof er))
                    snprintf(s->parent, sizeof s->parent, "%s", in.parent);
                free(js);
                free(jp);
            }
            if (list)
                for (char *q = list; (q = strstr(q, s->name)); q += L)
                    if ((q == list || q[-1] == '\n') && (q[L] == '\r' || q[L] == '\n' || !q[L])) {
                        s->on = 1;
                        break;
                    }
            n++;
        }
        closedir(dd);
    }
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && strcmp(it[j - 1].name, it[j].name) > 0; j--) {
            SafeItem t = it[j];
            it[j] = it[j - 1];
            it[j - 1] = t;
        }
    free(lb);
    free(pd);
    free(lp);
    return n;
}

static void safeSave(SafeItem *it, int n) {
    char *lp = plugList(), *b = xdup("");
    for (int i = 0; i < n; i++)
        if (it[i].on) b = catf(b, "%s\n", it[i].name);
    writeAll(lp, (unsigned char *)b, strlen(b));
    free(b);
    free(lp);
}

static int safeOpenDev(void) {
#ifdef _WIN32
    char exe[MAX_PATH];
    DWORD n = GetModuleFileNameA(NULL, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) die("jdh 의 위치를 알 수 없습니다");
    char *sl = strrchr(exe, '\\');
    if (sl) *sl = 0;
    char *dev = fmtdup("%s\\jbdev.exe", exe);
    if (!isFile(dev)) die("jbdev.exe 가 없습니다: %s", dev);
    if ((INT_PTR)ShellExecuteA(NULL, "open", dev, "--safe", NULL, SW_SHOWNORMAL) <= 32)
        die("JawBreaker Dev. 를 열 수 없습니다");
    printf("✔ 안전 모드로 JawBreaker Dev. 를 열었습니다 (플러그인을 불러오지 않음)\n");
    free(dev);
    return 0;
#else
    devLaunch("--safe", NULL);
    printf("✔ 안전 모드로 JawBreaker Dev. 를 열었습니다 (플러그인을 불러오지 않음)\n");
    return 0;
#endif
}

static int safeYes(const char *q) {
    char b[32];
    printf("%s (y/n) ", q);
    fflush(stdout);
    if (!fgets(b, sizeof b, stdin)) return 0;
    return b[0] == 'y' || b[0] == 'Y';
}

static int cmdSafe(int argc, char **argv) {
    if (argc > 2 && !strcmp(argv[2], "open")) return safeOpenDev();
    char *pd = plugDir();
    SafeItem it[128];
    printf(
        "JawBreaker Dev. 안전 모드\n  플러그인끼리 충돌해 Dev. 가 열리지 않거나 이상할 때 씁니다. 여기서 끄거나 지운 뒤 Dev. 를 엽니다.\n  플러그인 폴더: "
        "%s\n  (먼저 JawBreaker Dev. 를 모두 닫으십시오 — 열린 동안에는 DLL 을 지울 수 없습니다)\n",
        pd);
    for (;;) {
        int n = safeScan(it, 128);
        printf("\n");
        if (!n) printf("  (설치된 플러그인이 없습니다)\n");
        for (int i = 0; i < n; i++)
            printf("  %2d. [%s] %s%s%s%s%s\n", i + 1, it[i].on ? "켜짐" : "꺼짐", it[i].name, it[i].dir ? "/" : "",
                   it[i].parent[0] ? "  (부모 " : "", it[i].parent, it[i].parent[0] ? ")" : "");
        printf(
            "\n  번호 = 켜기 / 끄기 · a = 모두 끄기 · d 번호 = 지우기 · r = 전부 초기화 (모두 지움) · e = 안전 모드로 Dev. 열기 · q = 끝\n> ");
        fflush(stdout);
        char b[64];
        if (!fgets(b, sizeof b, stdin)) break;
        char *c = b;
        while (*c == ' ') c++;
        size_t L = strlen(c);
        while (L && (c[L - 1] == '\n' || c[L - 1] == '\r' || c[L - 1] == ' ')) c[--L] = 0;
        if (!*c) continue;
        if (!strcmp(c, "q")) break;
        if (!strcmp(c, "e")) {
            free(pd);
            return safeOpenDev();
        }
        if (!strcmp(c, "a")) {
            for (int i = 0; i < n; i++) it[i].on = 0;
            safeSave(it, n);
            printf("✔ 모두 껐습니다\n");
            continue;
        }
        if (!strcmp(c, "r")) {
            if (!safeYes("설치한 플러그인을 모두 지우고 켜진 목록도 비웁니다. 되돌릴 수 없습니다. 진행하겠습니까?"))
                continue;
            int bad = 0;
            for (int i = 0; i < n; i++) {
                char *p = fmtdup("%s/%s", pd, it[i].name);
                if (it[i].dir) rmTree(p);
                else remove(p);
                if (isFile(p) || isDir(p)) {
                    printf("✖ 지우지 못했습니다 (Dev. 가 열려 있습니까?): %s\n", it[i].name);
                    bad = 1;
                }
                free(p);
            }
            {
                char *dd = fmtdup("%s/_docs", pd);
                rmTree(dd);
                free(dd);
            }
            safeSave(it, 0);
            printf(bad ? "✖ 일부를 지우지 못했습니다\n" : "✔ 전부 초기화했습니다\n");
            continue;
        }
        if (c[0] == 'd') {
            int k = atoi(c + 1);
            if (k < 1 || k > n) {
                printf("✖ 번호가 없습니다\n");
                continue;
            }
            char q[400];
            snprintf(q, sizeof q, "'%s' 을(를) 지우겠습니까?", it[k - 1].name);
            if (!safeYes(q)) continue;
            char *p = fmtdup("%s/%s", pd, it[k - 1].name);
            if (it[k - 1].dir) rmTree(p);
            else remove(p);
            if (isFile(p) || isDir(p)) printf("✖ 지우지 못했습니다 (Dev. 가 열려 있습니까?): %s\n", it[k - 1].name);
            else {
                it[k - 1].on = 0;
                safeSave(it, n);
                printf("✔ 지웠습니다: %s\n", it[k - 1].name);
            }
            free(p);
            continue;
        }
        {
            int k = atoi(c);
            if (k < 1 || k > n) {
                printf("✖ 알 수 없는 입력입니다: %s\n", c);
                continue;
            }
            it[k - 1].on = !it[k - 1].on;
            /* 위계: 자식을 켜면 부모도 · 부모를 끄면 자식도 */
            for (int g = 0; g < 8; g++)
                for (int i = 0; i < n; i++)
                    for (int j = 0; j < n; j++)
                        if (it[i].parent[0] && !strcmp(it[i].parent, it[j].name)) {
                            if (it[k - 1].on && it[i].on && !it[j].on) {
                                it[j].on = 1;
                                printf("  부모 '%s' 도 켰습니다\n", it[j].name);
                            }
                            if (!it[j].on && it[i].on) {
                                it[i].on = 0;
                                printf("  자식 '%s' 도 껐습니다\n", it[i].name);
                            }
                        }
            safeSave(it, n);
            printf("✔ %s: %s\n", it[k - 1].name, it[k - 1].on ? "켰습니다" : "껐습니다");
        }
    }
    free(pd);
    return 0;
}
