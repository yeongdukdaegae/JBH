/* 콘솔 빌드 (jdh.c 가 include 함)
 *   jdh build deck    스팀 덱 — 리눅스 x64 실행 파일 + 전체 화면으로 켜는 run.sh 를 zip 으로 (승인 없이 됨)
 *   jdh build switch  닌텐도 스위치 홈브루 (.nro) — 이 PC 에 깔린 devkitPro 로 컴파일 (정식 게임이 아님)
 *   jdh build port    정식 이식용 소스 묶음 — 엔진 C 소스 + 게임 + 콘솔마다 채울 자리 (runtime/console)
 *   콘솔 층 = runtime/console (jb_console.h 를 모든 .c 앞에 넣음) */
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "../runtime/vendor/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "../runtime/vendor/stb_image_write.h"

static char *cnRuntime(char **sdkO) {
    char *sdk = sdkDir();
    if (!sdk) die("jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
    const char *e = getenv("JDH_RUNTIME");
    *sdkO = sdk;
    return e && *e ? xdup(e) : fmtdup("%s/runtime", sdk);
}

static void cnZipEnd(const char *out, Bb *body, Bb *cd, int ne) {
    Bb eo = {0};
    bbU32(&eo, 0x06054b50);
    bbU16(&eo, 0);
    bbU16(&eo, 0);
    bbU16(&eo, (unsigned)ne);
    bbU16(&eo, (unsigned)ne);
    bbU32(&eo, (uint32_t)cd->n);
    bbU32(&eo, (uint32_t)body->n);
    bbU16(&eo, 0);
    FILE *f = fopen(out, "wb");
    if (!f) die("파일을 만들 수 없습니다: %s", out);
    fwrite(body->b, 1, body->n, f);
    fwrite(cd->b, 1, cd->n, f);
    fwrite(eo.b, 1, eo.n, f);
    if (fclose(f)) die("파일을 쓰다가 실패했습니다: %s", out);
    free(body->b);
    free(cd->b);
    free(eo.b);
}

static void cnZipText(Bb *b, Bb *c, int *ne, const char *root, const char *rel, const char *t, unsigned mode) {
    char *n = fmtdup("%s/%s", root, rel);
    macZipAdd(b, c, ne, n, (const unsigned char *)t, strlen(t), mode);
    free(n);
}

static void cnZipFile(Bb *b, Bb *c, int *ne, const char *root, const char *rel, const char *path, unsigned mode) {
    size_t n;
    unsigned char *d = readAll(path, &n);
    if (!d) die("파일을 읽을 수 없습니다: %s", path);
    char *nm = fmtdup("%s/%s", root, rel);
    macZipAdd(b, c, ne, nm, d, n, mode);
    free(nm);
    free(d);
}

/* 콘솔 (스위치 · 정식 이식) 에서 돌 수 없는 것 */
static void cnGate(const char *pd) {
    if (isServerProj(pd) || nonJbMain(pd, NULL)) die("서버 프로젝트는 콘솔 게임으로 만들 수 없습니다");
    if (codeUsesPython(pd))
        die("Use python 은 콘솔에서 쓸 수 없습니다 — 그 부분을 JB 나 C (Use c) 로 옮긴 뒤 다시 만드십시오");
    if (codeUsesLocmitt(pd))
        printf("  ⚠ Locmitt 의 코드 교환 (lm.offer · answer · accept) 은 콘솔 판에 들어가지 않습니다\n");
}

/* ── 스팀 덱 ── */
static int cmdBuildDeck(const char *projArg, const char *outArg) {
    const char *pd = projDir(projArg);
    if (isServerProj(pd) || nonJbMain(pd, NULL)) die("서버 프로젝트는 스팀 덱 게임으로 만들 수 없습니다");
    char *name = projName(pd), *bd = fmtdup("%s/build/jdh/deck", pd);
    mkdirs(bd);
    char *bin = fmtdup("%s/game", bd);
    int t0 = TARGET;
    TARGET = TG_LINUX_X64;
    if (!CFN_OFF) CFN_PATH = cfnPrep(pd);
    printf("  스팀 덱 — 리눅스 x64 실행 파일을 먼저 만듭니다\n");
    cmdBuildExe(projArg, bin, 0, NULL);
    TARGET = t0;
    char *out = outArg ? xdup(outArg) : fmtdup("%s/%s-steamdeck.zip", pd, name);
    Bb b = {0}, c = {0};
    int ne = 0;
    char *d = fmtdup("%s/", name);
    macZipAdd(&b, &c, &ne, d, NULL, 0, 040755);
    free(d);
    cnZipFile(&b, &c, &ne, name, name, bin, 0100755);
    char *sh = fmtdup(
        "#!/bin/sh\n# 전체 화면으로 켭니다 (스팀 라이브러리에는 이 파일을 넣음)\ncd \"$(dirname \"$(readlink -f \"$0\")\")\" || exit 1\nexec "
        "\"./%s\" --fullscreen \"$@\"\n",
        name);
    cnZipText(&b, &c, &ne, name, "run.sh", sh, 0100755);
    free(sh);
    char *rd = fmtdup(
        "%s — 스팀 덱\n\n"
        "1. 데스크톱 모드에서 이 폴더를 홈 폴더에 풉니다\n"
        "2. 스팀 › 게임 추가 › 비 Steam 게임 추가 › 찾아보기 에서 run.sh 를 고릅니다\n"
        "3. 게임 모드에서 켭니다 (화면 1280x800 · 덱의 버튼과 스틱 = 게임패드 1)\n\n"
        "In Desktop Mode, extract this folder, then Steam > Add a Game > Add a Non-Steam Game > Browse > run.sh.\n",
        name);
    cnZipText(&b, &c, &ne, name, "README.txt", rd, 0100644);
    free(rd);
    size_t tot = b.n + c.n;
    cnZipEnd(out, &b, &c, ne);
    if (!codeUsesPad(pd))
        printf(
            "  ⚠ 코드에 게임패드 명령 (jaw.isPadInput · jaw.pad) 이 없습니다 — 스팀 덱의 버튼은 스팀 입력 설정으로 키보드 · 마우스에 이어야 합니다\n");
    printf("✔ 만들었습니다: %s (%.1f MB · 스팀 덱) — 풀어서 run.sh 를 「비 Steam 게임」 으로 추가합니다\n", out,
           tot / 1048576.0);
    free(out);
    free(bin);
    free(bd);
    free(name);
    return 0;
}

/* ── 닌텐도 스위치 홈브루 ── */
/* devkitPro 폴더 — DEVKITPRO (Windows 에서는 /opt/devkitpro 꼴이라 폴더가 없으면 건너뜀) · 기본 자리 */
static char *cnDevkit(void) {
    const char *c[] = {getenv("DEVKITPRO"), "C:/devkitPro", "D:/devkitPro", "/opt/devkitpro"};
    for (int i = 0; i < 4; i++)
        if (c[i] && *c[i]) {
            char *g = fmtdup("%s/devkitA64", c[i]);
            int ok = isDir(g);
            free(g);
            if (ok) {
                char *r = xdup(c[i]);
                for (char *q = r; *q; q++)
                    if (*q == '\\') *q = '/';
                return r;
            }
        }
    return NULL;
}

static long long cnStamp(const char *dir) { /* 폴더 안 파일의 크기 · 고친 때를 섞은 값 (소스가 바뀌면 다시 컴파일) */
    PList l = {NULL, 0};
    rawScan(dir, "", &l);
    long long h = l.n;
    for (int i = 0; i < l.n; i++) {
        char *f = fmtdup("%s/%s", dir, l.path[i]);
        struct stat st;
        if (!stat(f, &st)) h += (long long)st.st_size * 31 + (long long)st.st_mtime;
        free(f);
        free(l.path[i]);
    }
    free(l.path);
    return h;
}

static void cnIconJpg(const char *pd, const char *rt, const char *out) { /* 256x256 JPEG */
    size_t n = 0;
    int png = 0;
    char *from = NULL;
    unsigned char *b = projIcon(pd, 1, &n, &png, &from);
    if (!b) {
        char *d = fmtdup("%s/win/icon.png", rt);
        b = readAll(d, &n);
        free(d);
    }
    int w = 0, h = 0, k;
    unsigned char *px = b ? stbi_load_from_memory(b, (int)n, &w, &h, &k, 4) : NULL;
    free(b);
    if (!px) {
        printf("  ⚠ 아이콘 그림을 읽지 못해 devkitPro 의 기본 그림을 씁니다\n");
        return;
    }
    unsigned char *o = xalloc(256 * 256 * 3);
    double s = (w > h ? w : h) / 256.0;
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) { /* 칸 평균 · 투명한 곳은 검정 */
            double x0 = x * s - (256 * s - w) / 2, y0 = y * s - (256 * s - h) / 2, r[3] = {0, 0, 0}, sum = 0;
            int m = s > 1 ? (int)ceil(s) : 1;
            for (int j = 0; j < m; j++)
                for (int i = 0; i < m; i++) {
                    int sx = (int)floor(x0 + (i + 0.5) * s / m), sy = (int)floor(y0 + (j + 0.5) * s / m);
                    sum++;
                    if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
                    const unsigned char *q = px + (sy * w + sx) * 4;
                    for (int e = 0; e < 3; e++) r[e] += q[e] * q[3] / 255.0;
                }
            for (int e = 0; e < 3; e++) o[(y * 256 + x) * 3 + e] = (unsigned char)(r[e] / sum + 0.5);
        }
    stbi_write_jpg(out, 256, 256, 3, o, 90);
    free(o);
    stbi_image_free(px);
    if (from) printf("  아이콘: %s\n", from);
}

/* 여러 명령을 같이 돌림 (컴파일 · 코어의 절반, 1 ~ 6) — 하나라도 실패하면 0 */
typedef struct {
    char **cmd;
    int n, next, bad;
} CnPool;
#ifdef _WIN32
static CRITICAL_SECTION CNMU;
#define CNLOCK() EnterCriticalSection(&CNMU)
#define CNUNLOCK() LeaveCriticalSection(&CNMU)
static DWORD WINAPI cnWork(void *u) {
#else
#include <pthread.h>
static pthread_mutex_t CNMU = PTHREAD_MUTEX_INITIALIZER;
#define CNLOCK() pthread_mutex_lock(&CNMU)
#define CNUNLOCK() pthread_mutex_unlock(&CNMU)
static void *cnWork(void *u) {
#endif
    CnPool *p = u;
    for (;;) {
        CNLOCK();
        int i = p->bad ? p->n : p->next++;
        CNUNLOCK();
        if (i >= p->n) return 0;
        if (run(p->cmd[i])) {
            CNLOCK();
            p->bad = 1;
            CNUNLOCK();
        }
    }
}

static int cnRunAll(char **cmd, int n) {
    CnPool p = {cmd, n, 0, 0};
#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    int c = (int)si.dwNumberOfProcessors / 2;
    c = c < 1 ? 1 : c > 6 ? 6 : c;
    HANDLE t[6];
    InitializeCriticalSection(&CNMU);
    for (int i = 0; i < c; i++) t[i] = CreateThread(NULL, 0, cnWork, &p, 0, NULL);
    for (int i = 0; i < c; i++)
        if (t[i]) {
            WaitForSingleObject(t[i], INFINITE);
            CloseHandle(t[i]);
        }
    DeleteCriticalSection(&CNMU);
#else
    int c = (int)sysconf(_SC_NPROCESSORS_ONLN) / 2;
    c = c < 1 ? 1 : c > 6 ? 6 : c;
    pthread_t t[6];
    int ok[6];
    for (int i = 0; i < c; i++) ok[i] = !pthread_create(&t[i], NULL, cnWork, &p);
    for (int i = 0; i < c; i++)
        if (ok[i]) pthread_join(t[i], NULL);
#endif
    if (!p.bad) cnWork(&p); /* 스레드를 만들지 못했으면 여기서 */
    return !p.bad;
}

typedef struct {
    char *gen, **src;
    int *lib, n, js, nj;
} CnGen; /* 게임마다 만드는 소스 (라이브러리 표 · 라이브러리 C) */

static CnGen cnGenerate(const char *pd, const char *bd) {
    CnGen g;
    memset(&g, 0, sizeof g);
    char **jbx = jbxUsed(pd, &g.nj);
    for (int i = 0; i < g.nj; i++) {
        char *f = fmtdup("%s/%s", pd, jbx[i]);
        free(jbx[i]);
        jbx[i] = f;
    }
    int ns;
    SrcLib *sl = srcLibs(pd, &ns, 1);
    for (int k = 0; k < ns; k++) {
        jbx = realloc(jbx, sizeof(char *) * (g.nj + 1));
        jbx[g.nj++] = xdup(sl[k].jbx);
    }
    g.gen = genExtTable(bd, jbx, g.nj, &g.src, &g.lib, &g.n);
    if ((g.js = codeUsesJs(pd))) {
        jsModules(pd, &JS_MODS);
        KEEP_JS = 1;
    }
    return g;
}

static int cmdBuildSwitch(const char *projArg, const char *outArg) {
    const char *pd = projDir(projArg);
    cnGate(pd);
    char *sdk, *rt = cnRuntime(&sdk), *dk = cnDevkit();
    if (!dk)
        die("devkitPro 가 없습니다 — https://devkitpro.org/wiki/Getting_Started 에서 설치한 뒤 다시 만드십시오\n"
            "  설치할 때 Switch Development 를 고르고, 명령 창에서:  (dkp-)pacman -S switch-dev switch-sdl2\n"
            "  다른 폴더에 설치했으면 환경 변수 DEVKITPRO 에 그 폴더를 적습니다");
    char *sdla = fmtdup("%s/portlibs/switch/lib/libSDL2.a", dk);
    if (!isFile(sdla))
        die("devkitPro 에 스위치용 SDL2 가 없습니다 — (dkp-)pacman -S switch-sdl2 로 설치하십시오 (%s)", sdla);
#ifdef _WIN32
    {
        char *e = fmtdup("DEVKITPRO=%s", dk);
        _putenv(e);
    }
    const char *xe = ".exe";
#else
    setenv("DEVKITPRO", dk, 1);
    const char *xe = "";
#endif
    if (!CFN_OFF) CFN_PATH = cfnPrep(pd);
    char *name = projName(pd), *bd = fmtdup("%s/build/jdh/switch", pd), *od = fmtdup("%s/obj", bd),
         *ro = fmtdup("%s/romfs", bd);
    mkdirs(od);
    mkdirs(ro);
    char *cc = fmtdup("\"%s/devkitA64/bin/aarch64-none-elf-gcc%s\"", dk, xe),
         *cx = fmtdup("\"%s/devkitA64/bin/aarch64-none-elf-g++%s\"", dk, xe);
    const char *arch = "-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE";
    char *fl =
        fmtdup("%s -ffunction-sections -O2 -w -D__SWITCH__ -include \"%s/console/jb_console.h\" -I\"%s/console\" "
               "-I\"%s/console/include\" -I\"%s/libnx/include\" -I\"%s/portlibs/switch/include\" "
               "-I\"%s/portlibs/switch/include/SDL2\" -I\"%s/vendor\" -I\"%s/src\" -I\"%s\"",
               arch, rt, rt, rt, dk, dk, dk, rt, rt, sdk);
    CnGen g = cnGenerate(pd, bd);
    /* 엔진: 소스 · 도구가 그대로면 지난번 것을 씀 */
    char *sd = fmtdup("%s/src", rt), *cd = fmtdup("%s/console", rt), *kp = fmtdup("%s/key", od),
         *key = fmtdup("jdh %s\ndk %s\nsrc %lld\ncon %lld\n", JDH_VERSION, dk, cnStamp(sd), cnStamp(cd));
    size_t kl = 0;
    unsigned char *kb = isFile(kp) ? readAll(kp, &kl) : NULL;
    int fresh = !(kb && kl == strlen(key) && !memcmp(kb, key, kl));
    free(kb);
    if (fresh) remove(kp);
    char *rsp = xdup("");
    DIR *d = opendir(sd);
    struct dirent *e;
    int nc = 0;
    if (!d) die("실행기 소스가 없습니다: %s — JDH 를 다시 설치해 주세요", sd);
    char **S = NULL;
    int nS = 0;
    while ((e = readdir(d))) {
        const char *n = e->d_name;
        if (!endsWith(n, ".c") || !strncmp(n, "wasm", 4) || !strcmp(n, "ext_none.c") ||
            (CFN_PATH && !strcmp(n, "cfn_none.c")) || (!g.js && !strncmp(n, "qjs_", 4)))
            continue;
        S = realloc(S, sizeof(char *) * (nS + 1));
        S[nS++] = fmtdup("%s/%s", sd, n);
    }
    closedir(d);
    S = realloc(S, sizeof(char *) * (nS + 2));
    S[nS++] = fmtdup("%s/port_common.c", cd);
    S[nS++] = fmtdup("%s/port_switch.c", cd);
    printf("  스위치용으로 컴파일합니다 (처음에는 몇 분 걸릴 수 있습니다)…\n");
    char **Q = xalloc(sizeof(char *) * nS);
    for (int i = 0; i < nS; i++) {
        const char *bn = baseName(S[i]);
        int js = !strcmp(bn, "js.c") && g.js;
        char *o = fmtdup("%s/%.*s%s.o", od, (int)strlen(bn) - 2, bn, js ? "-js" : "");
        if (fresh || !isFile(o)) {
            Q[nc++] =
                fmtdup("%s %s%s -c -o \"%s\" \"%s\"", cc, fl, js || !strncmp(bn, "qjs_", 4) ? " -DJB_JS" : "", o, S[i]);
            remove(o);
        }
        rsp = catf(rsp, "\"%s\"\n", o);
        free(o);
        free(S[i]);
    }
    if (nc && !cnRunAll(Q, nc)) die("스위치용으로 컴파일하지 못했습니다 (위 메시지를 확인하세요)");
    writeAll(kp, key, strlen(key));
    if (!nc) printf("    엔진은 지난번에 만든 것을 씁니다\n");
    const char *own[] = {g.gen, CFN_PATH};
    for (int i = 0; i < 2; i++)
        if (own[i]) {
            char *o = fmtdup("%s/game%d.o", bd, i), *cmd = fmtdup("%s %s -c -o \"%s\" \"%s\"", cc, fl, o, own[i]);
            remove(o);
            if (run(cmd) || !isFile(o)) die("스위치용으로 컴파일하지 못했습니다: %s", own[i]);
            rsp = catf(rsp, "\"%s\"\n", o);
            free(cmd);
            free(o);
        }
    int cpp = 0;
    for (int q = 0; q < g.n; q++) {
        int xp = endsWith(g.src[q], ".cpp");
        cpp |= xp;
        char *o = fmtdup("%s/x%d_%d.o", bd, g.lib[q], q),
             *cmd = fmtdup("%s %s -DJDH_LIB=x%d -c -o \"%s\" \"%s\"", xp ? cx : cc, fl, g.lib[q], o, g.src[q]);
        remove(o);
        if (run(cmd) || !isFile(o)) die("라이브러리의 C 구현을 스위치용으로 컴파일하지 못했습니다: %s", g.src[q]);
        rsp = catf(rsp, "\"%s\"\n", o);
        free(cmd);
        free(o);
    }
    char *rf = fmtdup("%s/objs.txt", bd), *elf = fmtdup("%s/game.elf", bd), *nacp = fmtdup("%s/game.nacp", bd),
         *jpg = fmtdup("%s/icon.jpg", bd);
    writeAll(rf, rsp, strlen(rsp));
    remove(elf);
    remove(nacp);
    remove(jpg);
    char *ln = fmtdup("%s \"-specs=%s/libnx/switch.specs\" %s -Wl,--gc-sections \"@%s\" -L\"%s/portlibs/switch/lib\" "
                      "-L\"%s/libnx/lib\" -lSDL2 -lEGL -lglapi -ldrm_nouveau -lstdc++ -lnx -lm -lpthread -o \"%s\"",
                      cpp ? cx : cc, dk, arch, rf, dk, dk, elf);
    if (run(ln) || !isFile(elf)) die("스위치용 실행 파일을 잇지 못했습니다 (위 메시지를 확인하세요)");
    char *gp = fmtdup("%s/game.jbp", ro), *np = fmtdup("%s/name.txt", ro);
    macPayloadFile(gp, pd);
    writeAll(np, name, strlen(name));
    cnIconJpg(pd, rt, jpg);
    if (!isFile(jpg)) {
        char *dj = fmtdup("%s/libnx/default_icon.jpg", dk);
        copyFile(dj, jpg);
        free(dj);
    }
    char *au = projField(pd, "author"), *ve = projField(pd, "version");
    const char *A = au && *au ? au : "JawBreaker", *V = ve && *ve ? ve : "1.0";
    for (const char *t = A; *t; t++)
        if (*t == '"') A = "JawBreaker";
    for (const char *t = V; *t; t++)
        if (*t == '"') V = "1.0";
    char *nc1 = fmtdup("\"%s/tools/bin/nacptool%s\" --create \"%s\" \"%s\" \"%s\" \"%s\"", dk, xe, name, A, V, nacp);
    if (run(nc1) || !isFile(nacp)) die("게임 정보 (nacp) 를 만들지 못했습니다");
    char *out = outArg ? xdup(outArg) : fmtdup("%s/%s.nro", pd, name);
    remove(out);
    char *n2 = fmtdup("\"%s/tools/bin/elf2nro%s\" \"%s\" \"%s\" \"--icon=%s\" \"--nacp=%s\" \"--romfsdir=%s\"", dk, xe,
                      elf, out, jpg, nacp, ro);
    if (run(n2) || !isFile(out)) die(".nro 를 만들지 못했습니다");
    struct stat st;
    stat(out, &st);
    printf(
        "✔ 만들었습니다: %s (%.1f MB · 닌텐도 스위치 홈브루)\n  SD 카드의 switch 폴더에 넣습니다 · 저장은 switch/%s_data\n"
        "  ⚠ 홈브루는 개조한 본체에서만 돕니다 (닌텐도 약관 위반 — 본체가 온라인에서 차단될 수 있음) · 이 파일은 팔 수 없습니다. 정식 게임은 jdh build port --console switch\n",
        out, st.st_size / 1048576.0, name);
    return 0;
}

/* ── 정식 이식용 소스 묶음 ── */
static const char *cnReadme(const char *c) {
    return !strcmp(c, "switch")
               ? "## 닌텐도 스위치 · 스위치 2\n\n"
                 "1. Nintendo Developer Portal (https://developer.nintendo.com) 에서 개발자로 등록하고, 게임을 신청해 승인과 SDK · 개발용 기기를 받습니다\n"
                 "2. SDL2 의 스위치판은 승인받은 개발자에게만 줍니다 — SDL 개발팀에 승인된 사실을 알리고 받습니다 (https://wiki.libsdl.org)\n"
                 "3. SDK 의 컴파일러를 CMake 도구 파일 (toolchain) 로 정하고 아래 「빌드」 의 두 번째 명령을 씁니다\n"
                 "4. console/port_switch.c 의 「채울 곳」 을 SDK 의 함수로 바꿉니다 — 저장은 사용자 선택 · 저장 공간 열기 · 확정 (commit) 이 필요합니다\n"
           : !strcmp(c, "xbox")
               ? "## 엑스박스\n\n"
                 "1. ID@Xbox (https://www.xbox.com/developers/id) 에 신청해 승인과 Partner Center · 개발용 기기를 받습니다\n"
                 "2. Microsoft GDK 와 Xbox 확장 (승인받은 뒤) 을 설치합니다. SDL2 는 GDK 를 지원합니다 (SDL 소스의 docs/README-gdk.md)\n"
                 "3. 엑스박스의 컴파일러는 _WIN32 를 정의합니다 — 엔진의 Windows 부분 (파일 고르기 창 · 클립보드 · 알림 · 동영상) "
                 "가운데 콘솔에 없는 함수를 쓰는 곳을 JB_CONSOLE 로 막아야 합니다. 스레드는 pthread 를 쓰므로 pthread 호환 라이브러리도 필요합니다\n"
                 "4. console/port_xbox.c 의 「채울 곳」 을 GDK 의 함수로 바꿉니다 — 저장은 XGameSave 를 씁니다\n"
               : "## 플레이스테이션\n\n"
                 "1. PlayStation Partners (https://partners.playstation.net) 에 등록하고 승인과 SDK · 개발용 기기를 받습니다\n"
                 "2. SDL2 의 플레이스테이션판은 승인받은 개발자에게만 줍니다 — SDL 개발팀에 승인된 사실을 알리고 받습니다 (https://wiki.libsdl.org)\n"
                 "3. SDK 의 컴파일러를 CMake 도구 파일 (toolchain) 로 정하고 아래 「빌드」 의 두 번째 명령을 씁니다\n"
                 "4. console/port_ps.c 의 「채울 곳」 을 SDK 의 함수로 바꿉니다\n"
                 "5. OpenGL 이 없습니다 — 3D 는 엔진의 기본 그리기 (CPU) 로 돕니다. GPU 로 그리려면 runtime 의 render/r03b ~ r03f 에 해당하는 부분을 SDK 의 그래픽 함수로 새로 만들어야 합니다\n";
}

static int cmdBuildPort(const char *projArg, const char *outArg, const char *con) {
    const char *pd = projDir(projArg);
    cnGate(pd);
    if (!con) con = "switch";
    if (!strcmp(con, "playstation") || !strcmp(con, "ps5") || !strcmp(con, "ps4")) con = "ps";
    if (!strcmp(con, "switch2")) con = "switch";
    if (strcmp(con, "switch") && strcmp(con, "xbox") && strcmp(con, "ps"))
        die("알 수 없는 콘솔입니다: %s (switch · xbox · ps)", con);
    const char *title = !strcmp(con, "switch") ? "닌텐도 스위치 · 스위치 2"
                        : !strcmp(con, "xbox") ? "엑스박스"
                                               : "플레이스테이션";
    char *sdk, *rt = cnRuntime(&sdk);
    if (!CFN_OFF) CFN_PATH = cfnPrep(pd);
    char *name = projName(pd), *bd = fmtdup("%s/build/jdh/port", pd);
    mkdirs(bd);
    CnGen g = cnGenerate(pd, bd);
    char *root = fmtdup("%s-%s-port", name, con), *out = outArg ? xdup(outArg) : fmtdup("%s/%s.zip", pd, root);
    Bb b = {0}, c = {0};
    int ne = 0;
    const unsigned M = 0100644;
    const char *dirs[][2] = {{"src", "engine/src"}, {"vendor", "engine/vendor"}, {"console", "console"}};
    for (int k = 0; k < 3; k++) {
        char *dp = fmtdup("%s/%s", rt, dirs[k][0]);
        if (!isDir(dp)) die("실행기 소스가 없습니다: %s — JDH 를 다시 설치해 주세요", dp);
        PList l = {NULL, 0};
        rawScan(dp, "", &l);
        qsort(l.path, l.n, sizeof(char *), cmpStr);
        for (int i = 0; i < l.n; i++) {
            const char *n = l.path[i];
            if (k == 0 && (!strncmp(n, "wasm", 4) || !strcmp(n, "ext_none.c") ||
                           (CFN_PATH && !strcmp(n, "cfn_none.c")) || (!g.js && !strncmp(n, "qjs_", 4))))
                continue;
            /* 홈브루용 · 빈 판은 아래에서 */
            if (k == 2 && (!strcmp(n, "port_switch.c") || !strcmp(n, "port_template.c"))) continue;
            char *f = fmtdup("%s/%s", dp, n), *r = fmtdup("%s/%s", dirs[k][1], n);
            cnZipFile(&b, &c, &ne, root, r, f, M);
            free(f);
            free(r);
        }
        free(dp);
    }
    {
        char *f = fmtdup("%s/console/port_template.c", rt), *r = fmtdup("console/port_%s.c", con);
        cnZipFile(&b, &c, &ne, root, r, f, M);
        free(f);
        free(r);
    }
    {
        DIR *d = opendir(sdk);
        struct dirent *e;
        while (d && (e = readdir(d)))
            if (endsWith(e->d_name, ".h") && !strncmp(e->d_name, "jdh", 3) && strcmp(e->d_name, "jdh_plugin.h") &&
                strcmp(e->d_name, "jdh_port.h")) {
                char *f = fmtdup("%s/%s", sdk, e->d_name), *r = fmtdup("engine/sdk/%s", e->d_name);
                cnZipFile(&b, &c, &ne, root, r, f, M);
                free(f);
                free(r);
            }
        if (d) closedir(d);
    }
    cnZipFile(&b, &c, &ne, root, "gen/jdh_ext_gen.c", g.gen, M);
    if (CFN_PATH) cnZipFile(&b, &c, &ne, root, "gen/cfn.c", CFN_PATH, M);
    char *lib = xdup("");
    for (int q = 0; q < g.n; q++) {
        char *r = fmtdup("gen/lib%d/%s", g.lib[q], baseName(g.src[q]));
        cnZipFile(&b, &c, &ne, root, r, g.src[q], M);
        lib = catf(
            lib,
            "target_sources(game PRIVATE \"%s\")\nset_source_files_properties(\"%s\" PROPERTIES COMPILE_DEFINITIONS JDH_LIB=x%d)\n",
            r, r, g.lib[q]);
        free(r);
    }
    char *gp = fmtdup("%s/game.jbp", bd);
    macPayloadFile(gp, pd);
    cnZipFile(&b, &c, &ne, root, "assets/game.jbp", gp, M);
    {
        size_t n = 0;
        int png;
        char *from = NULL;
        unsigned char *ic = projIcon(pd, 1, &n, &png, &from);
        if (ic) {
            char *r = fmtdup("%s/assets/icon.png", root);
            macZipAdd(&b, &c, &ne, r, ic, n, M);
            free(r);
            free(ic);
        }
    }
    char *cm = fmtdup(
        "# %s — %s 이식 (jdh %s 이 만든 묶음)\n"
        "cmake_minimum_required(VERSION 3.16)\nproject(game C CXX)\nset(CMAKE_C_STANDARD "
        "11)\nset(CMAKE_C_EXTENSIONS ON)\nif(NOT CMAKE_BUILD_TYPE)\n  set(CMAKE_BUILD_TYPE Release)\nendif()\n"
        "set(JB_PORT \"%s\" CACHE STRING \"pc (리눅스 · 맥에서 확인) 또는 %s\")\n"
        "set(JB_SDL_INCLUDE \"\" CACHE PATH \"콘솔용 SDL2 의 머리 파일 폴더 (SDL.h 가 있는 곳)\")\nset(JB_SDL_LIBS \"\" CACHE "
        "STRING \"콘솔용 SDL2 와 SDK 라이브러리 (; 로 나눔)\")\n"
        "file(GLOB ENGINE engine/src/*.c gen/*.c)\nadd_executable(game ${ENGINE} console/port_common.c console/port_${JB_PORT}.c)\n%s"
        "target_include_directories(game PRIVATE console console/include engine/vendor engine/src engine/sdk)\n"
        "if(MSVC)\n  target_compile_options(game PRIVATE /FI${CMAKE_SOURCE_DIR}/console/jb_console.h "
        "/W0)\nelse()\n  target_compile_options(game PRIVATE -include ${CMAKE_SOURCE_DIR}/console/jb_console.h "
        "-w)\nendif()\n%s"
        "if(JB_PORT STREQUAL \"pc\")\n  find_package(PkgConfig REQUIRED)\n  pkg_check_modules(SDL2 REQUIRED "
        "sdl2)\n  find_package(Threads REQUIRED)\n"
        "  target_include_directories(game PRIVATE ${SDL2_INCLUDE_DIRS})\n  target_link_directories(game "
        "PRIVATE ${SDL2_LIBRARY_DIRS})\n  target_link_libraries(game PRIVATE ${SDL2_LIBRARIES} "
        "Threads::Threads m)\n"
        "else()\n  target_include_directories(game PRIVATE ${JB_SDL_INCLUDE})\n  target_link_libraries(game "
        "PRIVATE ${JB_SDL_LIBS})\nendif()\n",
        name, title, JDH_VERSION, con, con, lib, g.js ? "target_compile_definitions(game PRIVATE JB_JS)\n" : "");
    cnZipText(&b, &c, &ne, root, "CMakeLists.txt", cm, M);
    char *rd = fmtdup(
        "# %s — %s 이식용 묶음\n\n"
        "이 묶음은 바로 파는 게임 파일이 아니라 이식의 출발점입니다. 콘솔의 정식 개발 도구 (SDK) "
        "는 승인받은 개발자만 받을 수 있어 여기에 들어 있지 않습니다. JawBreaker 는 이 묶음이 실제 콘솔에서 도는지 확인하지 못했습니다.\n\n"
        "%s\n"
        "## 들어 있는 것\n\n| 자리 | 내용 |\n|---|---|\n| engine/ | JawBreaker 엔진의 C 소스 |\n| gen/ | 이 게임에서 만든 C (라이브러리 표 · "
        "컴파일된 함수) |\n| assets/game.jbp | 게임의 코드와 자료 — 콘솔 패키지의 자료 폴더에 그대로 넣음 |\n| assets/fonts/default.ttf | "
        "(직접 넣음) 기본 글꼴 — 콘솔에 넣어도 되는 라이선스의 글꼴 |\n| console/port_%s.c | 채울 곳 7개 (켜기 · 자료 · 저장 · 글꼴 · 언어 · 코어 · "
        "오류 창) |\n| console/port_pc.c | 리눅스 · 맥에서 도는 참고 판 |\n\n"
        "## 빌드\n\n먼저 PC 에서 (리눅스 · 맥 · SDL2 개발 파일 필요):\n\n    cmake -S . -B build-pc -DJB_PORT=pc && cmake "
        "--build build-pc -j\n    ./build-pc/game\n\n"
        "콘솔에서:\n\n    cmake -S . -B build -DJB_PORT=%s -DCMAKE_TOOLCHAIN_FILE=<SDK 의 도구 파일> "
        "-DJB_SDL_INCLUDE=<SDL2 머리 파일> -DJB_SDL_LIBS=\"<SDL2>;<SDK 라이브러리>\"\n    cmake --build build -j\n\n"
        "## 콘솔에서 되지 않는 것\n\nUse python · 다른 프로그램과 통신 · 파일 고르기 창 (jaw.openExFile) "
        "· 클립보드 · 운영체제 알림 · AVI 가 아닌 동영상 · https 와 wss (http 와 ws 는 됨).\n\n"
        "## 출시 전에\n\n- 게임패드만으로 모든 화면을 다닐 수 있어야 합니다 (jaw.isPadInput · jaw.pad)\n- 저장하는 동안 표시 · 패드가 빠졌을 때 멈춤 "
        "(jaw.pad.on) · 잠자기에서 돌아오기 등 콘솔의 검수 기준을 확인합니다\n- SDK 의 함수를 넣은 뒤의 소스는 비밀 유지 계약 때문에 공개 저장소에 올리지 않습니다\n- "
        "엔진이 쓰는 오픈 소스의 라이선스는 JawBreaker 의 NOTICE 를 따릅니다\n",
        name, title, cnReadme(con), con, con);
    cnZipText(&b, &c, &ne, root, "README.md", rd, M);
    size_t tot = b.n + c.n;
    cnZipEnd(out, &b, &c, ne);
    printf(
        "✔ 만들었습니다: %s (%.1f MB · 파일 %d개 · %s 이식용 소스)\n  바로 실행되는 게임이 아닙니다 — 승인받은 뒤 받는 SDK 로 컴파일합니다 (순서는 묶음의 README.md)\n",
        out, tot / 1048576.0, ne, title);
    return 0;
}
