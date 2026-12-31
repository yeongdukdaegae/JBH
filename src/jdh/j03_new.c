/* j03_new.c — .jbx 쓰기와 읽기 · jdh new · jdh lib
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- .jbx 쓰기 · 읽기 ---------- */
static void put32(FILE *f, uint32_t v) {
    unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16),
                          (unsigned char)(v >> 24)};
    fwrite(b, 1, 4, f);
}

static uint32_t get32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void jbxWrite(Lib *L, const char *out) {
    FILE *f = fopen(out, "wb");
    if (!f) die("파일을 쓸 수 없습니다: %s", out);
    fwrite("JBLX", 1, 4, f);
    put32(f, (uint32_t)(L->nents + 1));
    put32(f, 8);
    fwrite("jdl.json", 1, 8, f);
    put32(f, (uint32_t)L->manLen);
    fwrite(L->man, 1, L->manLen, f);
    for (int i = 0; i < L->nents; i++) {
        size_t nl = strlen(L->ents[i].name);
        put32(f, (uint32_t)nl);
        fwrite(L->ents[i].name, 1, nl, f);
        put32(f, (uint32_t)L->ents[i].len);
        fwrite(L->ents[i].data, 1, L->ents[i].len, f);
    }
    if (fclose(f)) die("파일을 쓰다가 실패했습니다: %s", out);
}

/* .jbx 의 선언을 읽음 (id · version) — 없거나 깨졌으면 끝 */
static JV *jbxManifest(const char *path, unsigned char **raw, size_t *rawLen) {
    size_t len;
    unsigned char *b = readAll(path, &len);
    if (!b) die("파일을 열 수 없습니다: %s", path);
    if (len < 8 || memcmp(b, "JBLX", 4)) die("%s 은(는) .jbx 파일이 아니거나 손상되었습니다", path);
    uint32_t n = get32(b + 4);
    size_t p = 8;
    for (uint32_t k = 0; k < n; k++) {
        if (p + 4 > len) die("%s 이(가) 손상되었습니다", path);
        uint32_t nl = get32(b + p);
        p += 4;
        if (p + nl + 4 > len) die("%s 이(가) 손상되었습니다", path);
        const unsigned char *name = b + p;
        p += nl;
        uint32_t sz = get32(b + p);
        p += 4;
        if (p + sz > len) die("%s 이(가) 손상되었습니다", path);
        if (nl == 8 && !memcmp(name, "jdl.json", 8)) {
            char *t = xalloc(sz + 1);
            memcpy(t, b + p, sz);
            t[sz] = 0;
            const char *err;
            int line;
            JV *j = jparse(t, &err, &line);
            if (!j) die("%s 의 선언을 읽을 수 없습니다 — %s", path, err);
            if (raw) {
                *raw = b;
                *rawLen = len;
            } else free(b);
            return j;
        }
        p += sz;
    }
    die("%s 에 선언(jdl.json)이 없습니다", path);
    return NULL;
}

/* ---------- 명령 ---------- */
static const char *TPL_C =
    "// %s — C 구현 (한 번만 씁니다: 웹에서는 WebAssembly 로, EXE 에서는 실행기와 함께 컴파일됩니다)\n"
    "//   웹에서는 격리된 공간에서 실행됩니다: 에디터 · 저장 공간 · 프로젝트 파일에는 닿지 못합니다.\n"
    "#include \"jdh.h\"\n"
    "#include <stdio.h>\n"
    "\n"
    "static int count;\n"
    "\n"
    "// 명령어: 코드에서  별칭.hello(\"이름\");\n"
    "JDH_COMMAND(hello, const char *name) {\n"
    "    char line[256];\n"
    "    count++;\n"
    "    snprintf(line, sizeof line, \"%%s, %%s\", jdh_t(\"HELLO\"), name);   // 보이는 글은 lang/<언어>.json 에서 (jdh_t · 없으면 키 그대로)\n"
    "    jdh_log(line);\n"
    "}\n"
    "\n"
    "// 인자가 없는 명령어는 void\n"
    "JDH_COMMAND(reset, void) { count = 0; }\n"
    "\n"
    "// 값: 코드에서  별칭.count   (명령어는 값을 돌려주지 않습니다 — 돌려줄 것은 값으로)\n"
    "JDH_VALUE(int, count) { return count; }\n"
    "\n"
    "// 리스트 · 행렬 인자: jdl.json 에 \"[int, ...]\" · \"[float, string]\" · \"matrix[2, 3]\" 처럼 쓰고, C 에서 받는 꼴은 jdh.h 맨 위에 있습니다.\n"
    "//   예)  \"avg\": { \"params\": [\"[float, ...]\"] }   →   JDH_COMMAND(avg, const double *items, int n) { … }\n"
    "//\n"
    "// 선택: JDH_INIT() { }  실행을 시작할 때 · JDH_FRAME(dt) { }  프레임마다 (dt = 지난 시간 ms) · JDH_STOP() { }  끝날 때\n"
    "//\n"
    "// 값 형식: int · float · string · bit · compound (C 는 JSON 글자를 돌려줌 — 예: return \"[1, \\\"a\\\", [2, 3]]\";)\n"
    "//\n"
    "// 엔진 기능 (그리기 · 오브젝트 읽기 · 쓰기 · 프로젝트 파일 읽기 · 네트워크 · 서버) 은 jdh.h 에 있습니다.\n"
    "//   쓰려면 jdl.json 의 \"permissions\" 에 \"draw\" · \"objects.read\" · \"objects.write\" · \"files.read\" · "
    "\"files.write\" · \"store\" · \"network\" · \"server\" 중 필요한 것을 적습니다.\n"
    "//   server = 이 PC 의 포트를 열고 HTTP · WebSocket 을 받음 (EXE 에서만): jdh_srv_listen(포트, JDH_SRV_LOCAL) "
    "로 열고 JDH_FRAME 에서 jdh_srv_next · jdh_srv_ws 로 꺼냄.\n";
static const char *TPL_JDL =
    "{\n"
    "  \"jdl\": 1,\n"
    "  \"id\": \"%s\",\n"
    "  \"version\": \"0.1.0\",\n"
    "  \"requires\": { \"engine\": \">=1.6\", \"libs\": [] },\n"
    "  \"permissions\": [],\n"
    "  \"commands\": {\n"
    "    \"hello\": { \"params\": [\"string\"], \"doc\": { \"ko\": \"이름을 받아 인사를 로그에 찍음\" } },\n"
    "    \"reset\": { \"params\": [] }\n"
    "  },\n"
    "  \"values\": { \"count\": \"int\" },\n"
    "  \"native\": [\"native/%s.c\"]\n"
    "}\n";
static const char *TPL_DOC =
    "# %s\n"
    "\n"
    "이 파일 (lore.md) 이 라이브러리 설명서입니다. jdh lib build 가 .jbx 에 넣고, 편집기에서 .jbx 를 열면 보입니다.\n"
    "\n"
    "```\n"
    "Use %s call 별칭;\n"
    "\n"
    "별칭.hello(\"이름\");     // 인사를 디버그 로그에 찍음\n"
    "별칭.reset();            // 횟수를 0 으로\n"
    "별칭.count               // 지금까지 hello 를 부른 횟수 (int)\n"
    "```\n";

static int cmdNewLib(const char *id) {
    if (!okName(id)) die("라이브러리 이름 '%s' 은(는) 쓸 수 없습니다 — 글자 · 숫자 · _ 만, 숫자로 시작하지 않게", id);
    if (inSet(id, BUILTIN)) die("'%s' 은(는) 내장 라이브러리 이름이라 쓸 수 없습니다", id);
    if (isDir(id) || isFile(id)) die("이미 '%s' 이(가) 있습니다", id);
    char *p;
    p = fmtdup("%s/native", id);
    mkdirs(p);
    free(p);
    char *t;
    p = fmtdup("%s/jdl.json", id);
    t = fmtdup(TPL_JDL, id, id);
    writeAll(p, t, strlen(t));
    free(p);
    free(t);
    p = fmtdup("%s/native/%s.c", id, id);
    t = fmtdup(TPL_C, id);
    writeAll(p, t, strlen(t));
    free(p);
    free(t);
    p = fmtdup("%s/lore.md", id);
    t = fmtdup(TPL_DOC, id, id);
    writeAll(p, t, strlen(t));
    free(p);
    free(t);
    p = fmtdup("%s/lang", id);
    mkdirs(p);
    free(p); /* 보이는 글 — ko · en · ja · zh-CN · zh-TW */
    {
        static const char *const LF[][2] = {
            {"ko", "안녕하세요"}, {"en", "hello"}, {"ja", "こんにちは"}, {"zh-CN", "你好"}, {"zh-TW", "你好"}};
        for (int i = 0; i < 5; i++) {
            p = fmtdup("%s/lang/%s.json", id, LF[i][0]);
            t = fmtdup("{\n  \"HELLO\": \"%s\"\n}\n", LF[i][1]);
            writeAll(p, t, strlen(t));
            free(p);
            free(t);
        }
    }
    printf(
        "✔ 라이브러리 틀을 만들었습니다: %s/\n    jdl.json        선언 (명령어 · 값 · 권한)\n    native/%s.c  C 구현\n    lore.md      "
        "   설명서 (doc/ 폴더에 여러 장을 둬도 됨)\n    lang/           보이는 글 (언어마다 {\"키\": \"글\"} "
        "· C 에서 jdh_t(\"키\"))\n  다음: cd %s → jdh lib check → jdh lib build\n",
        id, id, id);
    return 0;
}

/* 프로젝트의 run.bat — main 을 실행 (jdh run) · 줄 끝은 CRLF (cmd.exe) */
static const char *TPL_RUNBAT =
    "@echo off\r\n"
    "chcp 65001 >nul\r\n"
    "rem Jawbreaker: run this project's main (jdh run). Stop a long-running program (server) with Ctrl+C.\r\n"
    "cd /d \"%~dp0\"\r\n"
    "where jdh >nul 2>nul\r\n"
    "if errorlevel 1 (\r\n"
    "  echo jdh 를 찾을 수 없습니다 - JDH 가 설치되어 있는지 확인하세요.\r\n"
    "  pause\r\n"
    "  exit /b 1\r\n"
    ")\r\n"
    "jdh run .\r\n"
    "set JB_CODE=%errorlevel%\r\n"
    "rem JawBreaker Dev. (JDH_NOPAUSE=1) runs this without a window - only keep the window open when double-clicked\r\n"
    "if not defined JDH_NOPAUSE (\r\n"
    "  echo.\r\n"
    "  echo 실행이 끝났습니다 ^(종료 코드 %JB_CODE%^). 아무 키나 누르면 창을 닫습니다.\r\n"
    "  pause >nul\r\n"
    ")\r\n"
    "exit /b %JB_CODE%\r\n";
/* 리눅스 · macOS 의 run.sh — run.bat 과 같은 일 (터미널에서 ./run.sh · 파일 관리자에서 「실행」) */
static const char *TPL_RUNSH =
    "#!/bin/sh\n"
    "# Jawbreaker: run this project's main (jdh run). Stop a long-running program (server) with Ctrl+C.\n"
    "cd \"$(dirname \"$0\")\" || exit 1\n"
    "if ! command -v jdh >/dev/null 2>&1; then echo 'jdh 를 찾을 수 없습니다 - JDH 가 설치되어 있는지 (~/.local/bin) 확인하세요.'; exit 1; fi\n"
    "jdh run .\n"
    "code=$?\n"
    "if [ -z \"$JDH_NOPAUSE\" ] && [ -t 0 ]; then echo; printf '실행이 끝났습니다 (종료 코드 %s). Enter 를 누르면 닫습니다.' \"$code\"; read -r _; fi\n"
    "exit $code\n";
/* 리눅스 · macOS 의 server.sh — server.bat 과 같은 일 (jdh run . 이 main 의 종류 (jb · node · python · php) 를 보고 돌림) */
static const char *TPL_SERVERSH =
    "#!/bin/sh\n"
    "# Jawbreaker server: ./server.sh to start. Stop with Ctrl+C.\n"
    "cd \"$(dirname \"$0\")\" || exit 1\n"
    "if ! command -v jdh >/dev/null 2>&1; then echo 'jdh 를 찾을 수 없습니다 - JDH 가 설치되어 있는지 (~/.local/bin) 확인하세요.'; exit 1; fi\n"
    "exec jdh run .\n";
#ifdef _WIN32
#define SRV_SCRIPT "server.bat"
#else
#define SRV_SCRIPT "server.sh"
#endif
static int isServerProj(
    const char *pd) { /* server.bat 또는 server.sh 가 있으면 서버 프로젝트 (다른 OS 에서 만든 것도) */
    char *a = fmtdup("%s/server.bat", pd), *b = fmtdup("%s/server.sh", pd);
    int r = isFile(a) || isFile(b);
    free(a);
    free(b);
    return r;
}

static int cmdNewProject(const char *name) {
    if (isDir(name) || isFile(name)) die("이미 '%s' 이(가) 있습니다", name);
    char *p = fmtdup("%s/lib", name);
    mkdirs(p);
    free(p);
    char *t = fmtdup(
        "// Jawbreaker 프로젝트 파일 — 이 파일이 있는 폴더가 프로젝트 최상위입니다.\njbs 1\nname = %s\nmain = main.jb\n",
        baseName(name));
    p = fmtdup("%s/project.jbs", name);
    writeAll(p, t, strlen(t));
    free(p);
    free(t);
    t = fmtdup(
        "// 코드는 run{ } 안에 써야 실행됩니다.\nUse jawbreaker call jaw;\n\nrun{\n    print(\"Hello, %s\");\n}\n",
        baseName(name));
    p = fmtdup("%s/main.jb", name);
    writeAll(p, t, strlen(t));
    free(p);
    free(t);
#ifdef _WIN32
    p = fmtdup("%s/run.bat", name);
    writeAll(p, TPL_RUNBAT, strlen(TPL_RUNBAT));
    free(p);
    printf(
        "✔ 프로젝트를 만들었습니다: %s/\n    run.bat  두 번 누르면 main 을 실행 (서버도 이 창에서 · 끝내려면 Ctrl+C)\n",
        name);
#else
    p = fmtdup("%s/run.sh", name);
    writeAll(p, TPL_RUNSH, strlen(TPL_RUNSH));
    chmod(p, 0755);
    free(p);
    printf(
        "✔ 프로젝트를 만들었습니다: %s/\n    run.sh  ./run.sh 로 main 을 실행 (서버도 이 창에서 · 끝내려면 Ctrl+C)\n",
        name);
#endif
    return 0;
}

/* 서버 틀은 SDK 의 templates/server/ 에 (server.jb · server.js · server.py · server-<종류>.bat · serverSettings.json
 * · index.html) — 웹 판 에디터도 같은 파일을 씀 (editor/build.py 가 넣음) */
static unsigned char *tplRead(const char *sdk, const char *name, size_t *n) {
    char *src = fmtdup("%s/templates/server/%s", sdk, name);
    unsigned char *b = readAll(src, n);
    if (!b) die("서버 틀 파일이 없습니다: %s — JDH 를 다시 설치해 주세요", src);
    free(src);
    return b;
}

static void tplCopy(const char *sdk, const char *name, const char *dst) {
    size_t n;
    unsigned char *b = tplRead(sdk, name, &n);
    writeAll(dst, b, n);
    free(b);
}

static void setMain(const char *pd, const char *mainf) { /* project.jbs 의 main = 을 바꿈 (없으면 덧붙임) */
    char *jp = fmtdup("%s/project.jbs", pd);
    size_t n;
    char *t = (char *)readAll(jp, &n);
    if (!t) die("%s 을(를) 읽지 못했습니다", jp);
    char *o = xdup("");
    int done = 0;
    for (char *l = t; *l;) {
        char *e = strchr(l, '\n');
        size_t L = e ? (size_t)(e - l) : strlen(l);
        char *q = l;
        while (*q == ' ' || *q == '\t') q++;
        if (!done && !strncmp(q, "main", 4) && (q[4] == ' ' || q[4] == '\t' || q[4] == '=')) {
            o = catf(o, "main = %s\n", mainf);
            done = 1;
        } else o = catf(o, "%.*s\n", (int)L, l);
        if (!e) break;
        l = e + 1;
    }
    if (!done) o = catf(o, "main = %s\n", mainf);
    writeAll(jp, o, strlen(o));
    free(o);
    free(t);
    free(jp);
}

/* jdh new server <이름> [jb|node|python|php] — 서버 프로젝트 (main = server.jb · server.js · server.py · server.php ·
 *   server.bat 으로 돎 · run.bat 없음 · serverSettings.json)
 *   이미 있는 프로젝트 폴더면 그 프로젝트를 서버로 지정 (main 을 서버 코드로 · 손대지 않은 run.bat 은 지움 · 원래
 *     main 파일은 그대로 남음) */
static int cmdNewServer(const char *pd, const char *kind) {
    if (!kind) kind = "jb";
    if (strcmp(kind, "jb") && strcmp(kind, "node") && strcmp(kind, "python") && strcmp(kind, "php"))
        die("서버 종류는 jb · node · python · php 중 하나입니다: %s", kind);
    int conv = 0;
    if (isDir(pd)) {
        char *jbs = fmtdup("%s/project.jbs", pd);
        if (!isFile(jbs)) die("이미 '%s' 이(가) 있고 프로젝트 폴더 (project.jbs) 가 아닙니다", pd);
        free(jbs);
        conv = 1;
    } else if (isFile(pd)) die("이미 '%s' 이(가) 있습니다", pd);
    int js = !strcmp(kind, "node"), jb = !strcmp(kind, "jb"), ph = !strcmp(kind, "php");
    const char *code = jb ? "server.jb" : js ? "server.js" : ph ? "server.php" : "server.py";
    const char *bridgeF = jb ? NULL : js ? "jdh_bridge.js" : ph ? "jdh_bridge.php" : "jdh_bridge.py";
    const char *mine[] = {"server.bat", "server.sh", code, "serverSettings.json", bridgeF, NULL};
    for (int q = 0; mine[q]; q++) {
        char *x = fmtdup("%s/%s", pd, mine[q]);
        if (isFile(x))
            die("이미 %s 이(가) 있습니다 — 이미 서버로 지정된 프로젝트입니다 (지우거나 이름을 바꾼 뒤 다시)", x);
        free(x);
    }
    char *p, *t;
    char *sdk = sdkDir();
    if (!sdk) die("jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
    if (!conv) {
        p = fmtdup("%s/lib", pd);
        mkdirs(p);
        free(p);
        t = fmtdup(
            "// Jawbreaker 프로젝트 파일 — 이 파일이 있는 폴더가 프로젝트 최상위입니다.\njbs 1\nname = %s\nmain = %s\n",
            baseName(pd), code);
        p = fmtdup("%s/project.jbs", pd);
        writeAll(p, t, strlen(t));
        free(p);
        free(t);
    } else {
        setMain(pd, code);
        for (int q = 0; q < 2;
             q++) { /* 서버는 server.bat · server.sh 로 — jdh 가 만든 그대로인 run.bat · run.sh 만 지움 */
            const char *rn = q ? "run.sh" : "run.bat", *tp = q ? TPL_RUNSH : TPL_RUNBAT;
            p = fmtdup("%s/%s", pd, rn);
            size_t n;
            unsigned char *b = readAll(p, &n);
            if (b && n == strlen(tp) && !memcmp(b, tp, n)) remove(p);
            else if (b) printf("  %s 을 고친 적이 있어 남겨 두었습니다 — 서버는 " SRV_SCRIPT " 로 띄우십시오\n", rn);
            free(b);
            free(p);
        }
    }
    if (jb) {
        p = fmtdup("%s/lib", pd);
        mkdirs(p);
        free(p);
        p = fmtdup("%s/server.jb", pd);
        tplCopy(sdk, "server.jb", p);
        free(p);
        /* 기본 서버 세팅: lib/zerkit.jbl (설정 · 기록 · HTTP 도우미) · lib/ServerKit.jbx (게임 파일을 웹으로 · C) ·
         * www/ — 이미 있으면 그대로 */
        const char *kit[][2] = {{"libs/zerkit.jbl", "lib/zerkit.jbl"}, {"libs/ServerKit.jbx", "lib/ServerKit.jbx"}};
        for (int q = 0; q < 2; q++) {
            p = fmtdup("%s/%s", pd, kit[q][1]);
            if (isFile(p)) {
                free(p);
                continue;
            }
            char *src = fmtdup("%s/%s", sdk, kit[q][0]);
            size_t n;
            unsigned char *b = readAll(src, &n);
            if (!b) die("기본 서버 세팅 파일이 없습니다: %s — JDH 를 다시 설치해 주세요", src);
            writeAll(p, b, n);
            free(p);
            free(b);
            free(src);
        }
        p = fmtdup("%s/www", pd);
        mkdirs(p);
        free(p);
        p = fmtdup("%s/www/index.html", pd);
        if (!isFile(p)) tplCopy(sdk, "index.html", p);
        free(p);
    } else {
        const char *bf = bridgeF;
        char *src = fmtdup("%s/bridge/%s", sdk, bf);
        size_t n;
        unsigned char *b = readAll(src, &n);
        if (!b) die("도우미 파일이 없습니다: %s — JDH 를 다시 설치해 주세요", src);
        p = fmtdup("%s/%s", pd, bf);
        writeAll(p, b, n);
        free(p);
        free(b);
        free(src);
        p = fmtdup("%s/%s", pd, code);
        tplCopy(sdk, code, p);
        free(p);
    }
    p = fmtdup("%s/serverSettings.json", pd);
    tplCopy(sdk, "serverSettings.json", p);
    free(p);
#ifdef _WIN32
    {
        char *bn = fmtdup("server-%s.bat", kind);
        p = fmtdup("%s/server.bat", pd);
        tplCopy(sdk, bn, p);
        free(p);
        free(bn);
    }
    printf(
        "✔ %s (%s): %s/\n    server.bat           두 번 누르면 서버가 돎 (main = %s · 주소가 창에 나옴 · 끝내려면 Ctrl+C)\n    "
        "serverSettings.json  포트 · 이 PC 만 · 패킷 최대 · 초당 · 동시 접속 · 인증서\n    게임 (다른 프로젝트 · HTML · APK · EXE): "
        "zer.connect(\"srv\", \"ws://주소:7000\");\n",
        conv ? "프로젝트를 서버로 지정했습니다" : "서버 프로젝트를 만들었습니다", kind, pd, code);
#else
    p = fmtdup("%s/server.sh", pd);
    writeAll(p, TPL_SERVERSH, strlen(TPL_SERVERSH));
    chmod(p, 0755);
    free(p);
    printf(
        "✔ %s (%s): %s/\n    server.sh            ./server.sh 로 서버가 돎 (main = %s · 주소가 창에 나옴 · 끝내려면 Ctrl+C)\n  "
        "  serverSettings.json  포트 · 이 PC 만 · 패킷 최대 · 초당 · 동시 접속 · 인증서\n    게임 (다른 프로젝트 · HTML · APK · EXE): "
        "zer.connect(\"srv\", \"ws://주소:7000\");\n",
        conv ? "프로젝트를 서버로 지정했습니다" : "서버 프로젝트를 만들었습니다", kind, pd, code);
#endif
    return 0;
}

static int cmdLibCheck(const char *dir, Lib **out) {
    Lib *L = libLoad(dir);
    printf("검사: %s\n", L->dir);
    libPrepare(L);
    if (L->errors) printf("✖ 오류 %d개%s\n", L->errors, L->warns ? fmtdup(" · 주의 %d개", L->warns) : "");
    else printf("✔ 문제 없음%s — %s %s\n", L->warns ? fmtdup(" (주의 %d개)", L->warns) : "", L->id, L->version);
    if (out) *out = L;
    return L->errors ? 1 : 0;
}

static int cmdLibBuild(const char *dir, const char *outArg) {
    Lib *L;
    if (cmdLibCheck(dir, &L)) {
        puts("  굽지 않았습니다 — 위 오류를 먼저 고치세요");
        return 1;
    }
    char *out = outArg ? xdup(outArg) : fmtdup("%s/%s-%s.jbx", L->dir, L->id, L->version);
    jbxWrite(L, out);
    size_t total;
    unsigned char *b = readAll(out, &total);
    free(b);
    printf("✔ 구웠습니다: %s (%lu 바이트 · 파일 %d개)\n  적용: 프로젝트 폴더에서  jdh lib add %s\n", out,
           (unsigned long)total, L->nents + 1, out);
    return 0;
}

static const char *projDir(const char *arg) {
    const char *d = arg ? arg : ".";
    char *p = fmtdup("%s/project.jbs", d);
    if (!isFile(p)) die("%s 에 project.jbs 가 없습니다 — 프로젝트 폴더에서 실행하거나 폴더를 적어 주세요", d);
    free(p);
    return d;
}

/* 프로젝트의 사용자 라이브러리: lib 폴더의 .jbx (예전 프로젝트의 ext 폴더 것도 읽음) — 프로젝트 기준 상대 경로
 * ("lib/X.jbx") 를 이름 순으로 */
static char **jbxFind(const char *pd, int *count) {
    char **v = NULL;
    int n = 0;
    static const char *DIRS[] = {"lib", "ext"};
    for (int k = 0; k < 2; k++) {
        char *dir = fmtdup("%s/%s", pd, DIRS[k]);
        DIR *d = opendir(dir);
        if (d) {
            struct dirent *e;
            while ((e = readdir(d)))
                if (e->d_name[0] != '.' && endsWith(e->d_name, ".jbx")) {
                    v = realloc(v, sizeof(char *) * (n + 1));
                    v[n++] = fmtdup("%s/%s", DIRS[k], e->d_name);
                }
            closedir(d);
        }
        free(dir);
    }
    if (n) qsort(v, n, sizeof(char *), cmpStr);
    *count = n;
    return v;
}

static int cmdLibAdd(const char *jbx, const char *projArg) {
    const char *pd = projDir(projArg);
    unsigned char *raw;
    size_t len;
    JV *j = jbxManifest(jbx, &raw, &len);
    const char *id = jgets(j, "id"), *ver = jgets(j, "version");
    if (!id || !okName(id)) die("%s 의 선언에 올바른 id 가 없습니다", jbx);
    char *ext = fmtdup("%s/lib", pd);
    mkdirs(ext);
    char *dst = fmtdup("%s/%s.jbx", ext, id);
    int had = isFile(dst);
    /* 예전 자리 (ext/) 의 같은 라이브러리는 뺌 */
    {
        char *old = fmtdup("%s/ext/%s.jbx", pd, id);
        if (isFile(old)) remove(old);
        free(old);
    }
    writeAll(dst, raw, len);
    printf("✔ %s %s — %s: %s\n  코드에서:  Use %s call 별칭;\n", id, ver ? ver : "",
           had ? "새 파일로 바꿨습니다" : "프로젝트에 적용했습니다", dst, id);
    return 0;
}

static int cmdLibList(const char *projArg) {
    const char *pd = projDir(projArg);
    int nj;
    char **jl = jbxFind(pd, &nj);
    for (int q = 0; q < nj; q++) {
        char *p = fmtdup("%s/%s", pd, jl[q]);
        JV *j = jbxManifest(p, NULL, NULL);
        const char *id = jgets(j, "id"), *ver = jgets(j, "version");
        JV *cm = jget(j, "commands"), *vs = jget(j, "values"), *pm = jget(j, "permissions");
        printf("  %s %s — 명령어 %d개 · 값 %d개 · 권한: ", id ? id : "?", ver ? ver : "",
               cm && cm->k == J_OBJ ? cm->n : 0, vs && vs->k == J_OBJ ? vs->n : 0);
        if (!pm || pm->k != J_ARR || !pm->n) fputs("없음", stdout);
        else
            for (int i = 0; i < pm->n; i++)
                printf("%s%s", i ? ", " : "", pm->items[i]->k == J_STR ? pm->items[i]->str : "?");
        printf("  (%s)\n", jl[q]);
        free(p);
    }
    if (!nj) puts("  적용된 라이브러리가 없습니다 (lib/ 에 .jbx 가 없음)");
    return 0;
}

static int cmdLibRemove(const char *id, const char *projArg) {
    const char *pd = projDir(projArg);
    if (!okName(id)) die("라이브러리 이름이 올바르지 않습니다: %s", id);
    char *p = fmtdup("%s/lib/%s.jbx", pd, id);
    if (!isFile(p)) {
        free(p);
        p = fmtdup("%s/ext/%s.jbx", pd, id);
    } /* 예전 자리 */
    if (!isFile(p)) die("이 프로젝트에 '%s' 라이브러리가 없습니다 (lib/%s.jbx)", id, id);
    if (remove(p)) die("지울 수 없습니다: %s", p);
    printf("✔ %s 을(를) 프로젝트에서 뺐습니다\n", id);
    return 0;
}
