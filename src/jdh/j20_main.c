/* j20_main.c — 콘솔 게임기 변환 · main
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

int main(int argc, char **argv) {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    {
        char me[MAX_PATH];
        DWORD mn = GetModuleFileNameA(NULL, me, MAX_PATH);
        if (mn && mn < MAX_PATH) {
            char *sl = strrchr(me, '\\');
            if (sl) {
                *sl = 0;
                EXEDIR = xdup(me);
            }
        }
    }
#elif defined(__APPLE__)
    {
        char me0[4096], me[4096];
        uint32_t sz = sizeof me0;
        if (!_NSGetExecutablePath(me0, &sz) && realpath(me0, me)) {
            char *sl = strrchr(me, '/');
            if (sl) {
                *sl = 0;
                EXEDIR = xdup(me);
            }
        }
    }
#else
    {
        char me[4096];
        ssize_t mn = readlink("/proc/self/exe", me, sizeof me - 1);
        if (mn > 0) {
            me[mn] = 0;
            char *sl = strrchr(me, '/');
            if (sl) {
                *sl = 0;
                EXEDIR = xdup(me);
            }
        }
    }
#endif
    if (argc < 2 || !strcmp(argv[1], "-h") || !strcmp(argv[1], "--help") || !strcmp(argv[1], "help")) {
        usage();
        return argc < 2 ? 2 : 0;
    }
    expEnv();
    /* jdh build exe · run · check --target windows|linux|linux-arm64 */
    for (int i = 2; i < argc; i++)
        if (!strcmp(argv[i], "--target") || !strncmp(argv[i], "--target=", 9)) {
            const char *v = argv[i][8] == '=' ? argv[i] + 9 : i + 1 < argc ? argv[i + 1] : NULL;
            if (!v) die("--target 뒤에 대상이 필요합니다 (windows · linux · linux-arm64)");
            TARGET = targetParse(v);
            int k = argv[i][8] == '=' ? 1 : 2;
            for (int j = i; j + k < argc; j++) argv[j] = argv[j + k];
            argc -= k;
            i--;
        }
    const char *a = argv[1], *b = argc > 2 ? argv[2] : NULL;
    if (!strcmp(a, "version")) {
        puts("jdh " JDH_VERSION);
        return 0;
    }
    if (!strcmp(a, "open")) return cmdOpen(b);
    if (!strcmp(a, "safe")) return cmdSafe(argc, argv);
    if (!strcmp(a, "port")) return cmdPort(argc, argv);
    if (!strcmp(a, "plugin")) return cmdPlugin(argc, argv);
    if (!strcmp(a, "update")) {
        int check = 0, yes = 0, repair = 0;
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "--check")) check = 1;
            else if (!strcmp(argv[i], "--yes") || !strcmp(argv[i], "-y")) yes = 1;
            else if (!strcmp(argv[i], "--repair")) repair = 1;
            else if (!strcmp(argv[i], "--pause")) DIE_PAUSE = 1;
            else if (!strcmp(argv[i], "--progress")) UPD_PROG = 1;
            else die("알 수 없는 옵션입니다: %s (jdh update [--check | --yes | --repair])", argv[i]);
        }
        return cmdUpdate(check, yes, repair);
    }
    if (!strcmp(a, "pack-update")) {
        if (argc != 5 && !(argc == 7 && !strcmp(argv[5], "--prev")))
            die("jdh pack-update <배포 폴더> <만들 폴더> <버전> [--prev <지난 릴리스 파일 폴더>]");
        return cmdPackUpdate(argv[2], argv[3], argv[4], argc == 7 ? argv[6] : NULL);
    }
    if (!strcmp(a, "new") && b) {
        if (argc < 4 && strcmp(b, "server")) die("이름이 필요합니다: jdh new %s <이름>", b);
        if (!strcmp(b, "lib")) return cmdNewLib(argv[3]);
        if (!strcmp(b, "project")) return cmdNewProject(argv[3]);
    }
    /* jdh new server [jb|node|python|php] [프로젝트] — 순서는 아무렇게나 (예전 꼴 <이름> [종류] 도) */
    if (!strcmp(a, "new") && b && !strcmp(b, "server")) {
        const char *kind = NULL, *pj = NULL;
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "jb") || !strcmp(argv[i], "node") || !strcmp(argv[i], "python") ||
                !strcmp(argv[i], "php"))
                kind = argv[i];
            else if (argv[i][0] == '-') die("알 수 없는 옵션입니다: %s", argv[i]);
            else pj = argv[i];
        }
        return cmdNewServer(pj ? pj : ".", kind);
    }
    if (!strcmp(a, "run")) {
        const char *pj = NULL, *mf = NULL;
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "--main")) {
                if (++i >= argc) die("--main 뒤에 .jb 파일이 필요합니다");
                mf = argv[i];
            } else if (!strcmp(argv[i], "--debug")) RUN_DEBUG = 1;
            else if (!strcmp(argv[i], "--compile")) RUN_COMPILE = 1;
            /* 미리보기 (Emulator 플러그인) */
            else if ((!strcmp(argv[i], "--shot") || !strcmp(argv[i], "--shot-at") || !strcmp(argv[i], "--size") ||
                      !strcmp(argv[i], "--ref") || !strcmp(argv[i], "--record") || !strncmp(argv[i], "--rec-", 6)) &&
                     i + 1 < argc) {
                size_t L = strlen(RUN_PASS);
                snprintf(RUN_PASS + L, sizeof RUN_PASS - L, " %s \"%s\"", argv[i], argv[i + 1]);
                i++;
                RUN_PREVIEW = 1;
            } else if (!strcmp(argv[i], "--hide") || !strcmp(argv[i], "--mute")) {
                size_t L = strlen(RUN_PASS);
                snprintf(RUN_PASS + L, sizeof RUN_PASS - L, " %s", argv[i]);
                RUN_PREVIEW = 1;
            } else if (argv[i][0] == '-') die("알 수 없는 옵션입니다: %s", argv[i]);
            else pj = argv[i];
        }
        lockGate(pj);
        return cmdRun(pj, mf);
    }
    if (!strcmp(a, "lock")) return cmdLock(b);
    if (!strcmp(a, "verify")) return cmdVerify(b);
    if (!strcmp(a, "check")) {
        ERR_OUT = 1;
        const char *pj = NULL, *only = NULL;
        int all = 0;
        for (int i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "--all")) all = 1;
            else if (!pj) pj = argv[i];
            else if (!only) only = argv[i];
            else die("파일은 하나만 줄 수 있습니다: %s (모든 .jb = jdh check 프로젝트 --all)", argv[i]);
        }
        return cmdCheck(pj, only, all);
    }
    if (!strcmp(a, "build")) ERR_OUT = 1;
    if (!strcmp(a, "build") && b && !strcmp(b, "html")) {
        const char *pj = NULL, *out = NULL, *lang = NULL;
        const char *ram = NULL;
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "-o")) {
                if (++i >= argc) die("-o 뒤에 파일 이름이 필요합니다");
                out = argv[i];
            } else if (!strcmp(argv[i], "--lang")) {
                if (++i >= argc) die("--lang 뒤에 언어가 필요합니다 (ko · en · ja · zh-CN · zh-TW)");
                lang = argv[i];
            } else if (!strcmp(argv[i], "--ram")) {
                if (++i >= argc) die("--ram 뒤에 auto 나 MB 수가 필요합니다");
                ram = argv[i];
            } else if (!strcmp(argv[i], "--interp")) CFN_OFF = 1;
            else pj = argv[i];
        }
        lockGate(pj);
        buildCheck(pj);
        return cmdBuildHtml(pj, out, lang, ram);
    }
    if (!strcmp(a, "build") && b && (!strcmp(b, "apk") || !strcmp(b, "aab"))) {
        const char *pj = NULL;
        ApkOpt o;
        memset(&o, 0, sizeof o);
        o.aab = !strcmp(b, "aab");
        for (int i = 3; i < argc; i++) {
            const char *x = argv[i];
            const char **dst = NULL;
            if (!strcmp(x, "-o")) dst = &o.out;
            else if (!strcmp(x, "--lang")) dst = &o.lang;
            else if (!strcmp(x, "--label")) dst = &o.label;
            else if (!strcmp(x, "--pkg")) dst = &o.pkg;
            else if (!strcmp(x, "--version-name")) dst = &o.vname;
            else if (!strcmp(x, "--orientation")) dst = &o.orient;
            else if (!strcmp(x, "--icon")) dst = &o.icon;
            else if (!strcmp(x, "--ram")) dst = &o.ram;
            else if (!strcmp(x, "--version-code")) {
                if (++i >= argc) die("--version-code 뒤에 수가 필요합니다");
                o.vcode = strtol(argv[i], NULL, 10);
                continue;
            } else if (!strcmp(x, "--interp")) {
                CFN_OFF = 1;
                continue;
            } else if (!strcmp(x, "--html")) dst = &o.html;
            else if (!strcmp(x, "--editor")) {
                o.editor = 1;
                continue;
            } else if (x[0] == '-') die("알 수 없는 옵션입니다: %s", x);
            else {
                pj = x;
                continue;
            }
            if (++i >= argc) die("%s 뒤에 값이 필요합니다", x);
            *dst = argv[i];
        }
        if (!o.html) {
            lockGate(pj);
            if (!o.editor) buildCheck(pj);
        }
        return cmdBuildApk(pj, &o);
    }
    if (!strcmp(a, "apk-key")) return cmdApkKey(b, argc > 3 ? argv[3] : NULL);
    /* 콘솔 (jdh_console.c) */
    if (!strcmp(a, "build") && b && (!strcmp(b, "deck") || !strcmp(b, "switch") || !strcmp(b, "port"))) {
        const char *pj = NULL, *out = NULL, *con = NULL;
        for (int i = 3; i < argc; i++) {
            const char *x = argv[i];
            if (!strcmp(x, "-o")) {
                if (++i >= argc) die("-o 뒤에 파일 이름이 필요합니다");
                out = argv[i];
            } else if (!strcmp(x, "--console") && !strcmp(b, "port")) {
                if (++i >= argc) die("--console 뒤에 콘솔이 필요합니다 (switch · xbox · ps)");
                con = argv[i];
            } else if (!strcmp(x, "--interp")) CFN_OFF = 1;
            else if (x[0] == '-') die("알 수 없는 옵션입니다: %s", x);
            else pj = x;
        }
        lockGate(pj);
        buildCheck(pj);
        return !strcmp(b, "deck")     ? cmdBuildDeck(pj, out)
               : !strcmp(b, "switch") ? cmdBuildSwitch(pj, out)
                                      : cmdBuildPort(pj, out, con);
    }
    if (!strcmp(a, "build") && b && !strcmp(b, "exe")) {
        const char *pj = NULL, *out = NULL;
        int con = 0; /* --console: 디버그 창 (콘솔 · print · 오류) 이 같이 뜨는 EXE (Dev. 이 빌드 전에 물음) */
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "-o")) {
                if (++i >= argc) die("-o 뒤에 파일 이름이 필요합니다");
                out = argv[i];
            } else if (!strcmp(argv[i], "--interp")) CFN_OFF = 1;
            else if (!strcmp(argv[i], "--console")) con = 1;
            else pj = argv[i];
        }
        { /* 서버 프로젝트 (server.bat): jb 면 콘솔 창 + (dis 를 쓰면) 모니터 창 · node · python 은 EXE 로 만들 수 없음 */
            lockGate(pj);
            buildCheck(pj);
            const char *pd = projDir(pj);
            int srv = isServerProj(pd);
            const char *nj = nonJbMain(pd, NULL);
            if (nj) {
                KEEP_SRV = 1;
                srv = 1;
                printf(
                    "  %s 서버 — 콘솔 EXE 가 프로젝트 파일을 <이름>_data/ 에 풀고 그 PC 의 %s 로 돌립니다 (상호 운용 · %s 가 깔려 있어야 함)\n",
                    endsWith(nj, ".py")    ? "Python"
                    : endsWith(nj, ".php") ? "PHP"
                                           : "Node.js",
                    endsWith(nj, ".py")    ? "python"
                    : endsWith(nj, ".php") ? "php"
                                           : "node",
                    endsWith(nj, ".py")    ? "Python"
                    : endsWith(nj, ".php") ? "PHP"
                                           : "Node.js");
            }
            if (srv)
                printf(
                    "  서버 프로젝트 — 콘솔 창이 있는 EXE 로 만듭니다 (serverSettings.json 은 EXE 옆의 것을 먼저 읽음)\n");
            /* 컴파일러 1단계: 이 PC 에서 도는 실행기 (jdh run 과 같은 run-base) 로 값 함수를 C 로 바꾼 뒤 같이 컴파일
             * */
            if (!nj && !CFN_OFF) {
                CFN_PATH = cfnPrep(pd);
            }
            if (con && !srv) printf("  디버그 창 (콘솔) 이 같이 뜨는 EXE 로 만듭니다 (print · 오류가 그 창에 보임)\n");
            return cmdBuildExe(pj, out, srv || con, NULL);
        }
    }
    if (!strcmp(a, "lib") && b) {
        if (!strcmp(b, "check")) return cmdLibCheck(argc > 3 ? argv[3] : ".", NULL);
        if (!strcmp(b, "build")) {
            const char *dir = ".", *out = NULL;
            for (int i = 3; i < argc; i++) {
                if (!strcmp(argv[i], "-o")) {
                    if (++i >= argc) die("-o 뒤에 파일 이름이 필요합니다");
                    out = argv[i];
                } else dir = argv[i];
            }
            return cmdLibBuild(dir, out);
        }
        if (!strcmp(b, "add")) {
            if (argc < 4) die(".jbx 파일이 필요합니다: jdh lib add <.jbx> [프로젝트 폴더]");
            return cmdLibAdd(argv[3], argc > 4 ? argv[4] : NULL);
        }
        if (!strcmp(b, "list")) return cmdLibList(argc > 3 ? argv[3] : NULL);
        if (!strcmp(b, "remove")) {
            if (argc < 4) die("라이브러리 이름이 필요합니다: jdh lib remove <id> [프로젝트 폴더]");
            return cmdLibRemove(argv[3], argc > 4 ? argv[4] : NULL);
        }
    }
    usage();
    return 2;
}
