/* j06_target.c — 대상 고르기 · 컴파일한 함수 · 아이콘
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static int codeUsesLocmitt(const char *pd);
static int codeUsesPython(const char *pd);
static void pyModules(const char *pd, PList *out);

/* 코드 (.jb · .jbl) 에 `Use <이름>` 이 있는지 — 줄의 // 뒤 · 따옴표 안은 셈하지 않음 (어느 파일이든 하나라도 있으면
 * 씀 · 넉넉하게) */
static int codeUsesId(const char *pd, const char *id) {
    PList pl = {NULL, 0};
    projScan(pd, "", &pl);
    int r = 0;
    size_t il = strlen(id);
    for (int i = 0; i < pl.n && !r; i++) {
        if (!endsWith(pl.path[i], ".jb") && !endsWith(pl.path[i], ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, pl.path[i]);
        char *t = (char *)readAll(fp, NULL);
        free(fp);
        if (!t) continue;
        int inStr = 0, inCom = 0;
        for (char *q = t; *q && !r; q++) {
            if (*q == '\n') {
                inStr = 0;
                inCom = 0;
                continue;
            }
            if (inCom) continue;
            if (*q == '"') {
                inStr = !inStr;
                continue;
            }
            if (inStr) continue;
            if (q[0] == '/' && q[1] == '/') {
                inCom = 1;
                continue;
            }
            if (strncmp(q, "Use", 3) || (q > t && (isalnum((unsigned char)q[-1]) || q[-1] == '_'))) continue;
            char *e = q + 3;
            if (*e != ' ' && *e != '\t') continue;
            while (*e == ' ' || *e == '\t') e++;
            if (!strncmp(e, id, il) && !isalnum((unsigned char)e[il]) && e[il] != '_') r = 1;
        }
        free(t);
    }
    for (int i = 0; i < pl.n; i++) free(pl.path[i]);
    free(pl.path);
    return r;
}

/* 넣을 사용자 라이브러리: lib/*.jbx 가운데 코드가 Use 하는 것만 (선언의 id 로 · 0.9.3b) — requires.libs 는 내장 라이브러리만이라 따라 넣을 것 없음 */
static char **jbxUsed(const char *pd, int *count) {
    int n;
    char **v = jbxFind(pd, &n), **o = NULL;
    int m = 0;
    for (int i = 0; i < n; i++) {
        char *full = fmtdup("%s/%s", pd, v[i]);
        JV *j = jbxManifest(full, NULL, NULL);
        free(full);
        const char *id = jgets(j, "id");
        if (id && codeUsesId(pd, id)) {
            o = realloc(o, sizeof(char *) * (m + 1));
            o[m++] = v[i];
        } else {
            printf("  · %s — 코드에 Use %s 가 없어 넣지 않습니다\n", v[i], id ? id : "?");
            free(v[i]);
        }
    }
    free(v);
    *count = m;
    return o;
}

/* 실행 파일의 대상 (jdh build exe --target) — 기본 = jdh 가 도는 운영체제 */
/* TG_MAC = arm64 + x64 를 합친 universal */
enum { TG_WIN = 1, TG_LINUX_X64, TG_LINUX_ARM64, TG_MAC_ARM64, TG_MAC_X64, TG_MAC };

#define IS_MAC(t) ((t) >= TG_MAC_ARM64)
#ifdef _WIN32
static int TARGET = TG_WIN;
#elif defined(__APPLE__) && defined(__aarch64__)
static int TARGET = TG_MAC_ARM64;
#elif defined(__APPLE__)
static int TARGET = TG_MAC_X64;
#elif defined(__aarch64__)
static int TARGET = TG_LINUX_ARM64;
#else
static int TARGET = TG_LINUX_X64;
#endif
static int targetParse(const char *t) {
    if (!strcmp(t, "windows") || !strcmp(t, "win") || !strcmp(t, "windows-x64")) return TG_WIN;
    if (!strcmp(t, "linux") || !strcmp(t, "linux-x64") || !strcmp(t, "linux-x86_64")) return TG_LINUX_X64;
    if (!strcmp(t, "linux-arm64") || !strcmp(t, "linux-aarch64")) return TG_LINUX_ARM64;
    if (!strcmp(t, "mac") || !strcmp(t, "macos") || !strcmp(t, "mac-universal")) return TG_MAC;
    if (!strcmp(t, "mac-arm64") || !strcmp(t, "macos-arm64")) return TG_MAC_ARM64;
    if (!strcmp(t, "mac-x64") || !strcmp(t, "macos-x64") || !strcmp(t, "mac-intel")) return TG_MAC_X64;
    die("알 수 없는 대상입니다: %s (windows · linux · linux-arm64 · mac · mac-arm64 · mac-x64)", t);
    return 0;
}

static const char *EXT(void) { return TARGET == TG_WIN ? ".exe" : ""; } /* 실행 파일 끝 */

static int hostRuns(void) { /* 만든 실행 파일을 이 PC 에서 바로 돌릴 수 있는지 (jdh run · check) */
#ifdef _WIN32
    return TARGET == TG_WIN;
#elif defined(__APPLE__)
    return IS_MAC(TARGET); /* Apple Silicon 은 Rosetta 로 x64 도 돎 */
#elif defined(__aarch64__)
    return TARGET == TG_LINUX_ARM64;
#else
    return TARGET == TG_LINUX_X64;
#endif
}

static const char *targetName(void) {
    return TARGET == TG_WIN           ? "Windows x64"
           : TARGET == TG_LINUX_ARM64 ? "리눅스 arm64"
           : TARGET == TG_LINUX_X64   ? "리눅스 x64"
           : TARGET == TG_MAC_ARM64   ? "맥 arm64"
           : TARGET == TG_MAC_X64     ? "맥 x64"
                                      : "맥 (arm64 + x64)";
}

/* 리눅스 대상의 SDL2: 실행 때는 그 PC 의 libSDL2-2.0.so.0 (거의 모든 데스크톱 배포판에 있음) — 링크에는 이름만 있는
 *   빈 판 (stub) 을 그 자리에서 만들어 씀
 *   (어느 운영체제 · CPU 에서든 zig 로 만들 수 있게 · 시스템 SDL2 개발 파일이 없어도 됨) · 함수 이름 = SDK 의
 *     runtime/linux/sdl2.syms */
static char *linuxSdlStub(const char *zig, const char *tg, const char *rt, const char *bd) {
    char *syms = fmtdup("%s/linux/sdl2.syms", rt);
    size_t n;
    char *list = (char *)readAll(syms, &n);
    if (!list) die("SDL2 함수 목록이 없습니다: %s — JDH 를 다시 설치해 주세요", syms);
    int mac = IS_MAC(TARGET);
    char *dir = fmtdup("%s/sdl-%s%s", bd, mac ? "mac-" : "",
                       TARGET == TG_LINUX_ARM64 || TARGET == TG_MAC_ARM64 ? "arm64" : "x64");
    mkdirs(dir);
    char *so = fmtdup(mac ? "%s/libSDL2-2.0.0.dylib" : "%s/libSDL2-2.0.so.0", dir), *kp = fmtdup("%s/key", dir),
         *key = fmtdup("%s\n%zu\n%s\n%s", tg, n, JDH_VERSION, mac ? "framework\n" : "");
    size_t kl = 0;
    unsigned char *kb = isFile(so) && isFile(kp) ? readAll(kp, &kl) : NULL;
    if (!(kb && kl == strlen(key) && !memcmp(kb, key, kl))) {
        char *c = xdup("/* jdh 가 만든 파일 — 링크용 SDL2 (함수 이름만 · 실행 때는 시스템의 libSDL2-2.0.so.0) */\n");
        for (char *p = list, *e; p < list + n; p = e + 1) {
            e = memchr(p, '\n', (size_t)(list + n - p));
            if (!e) e = list + n;
            size_t L = (size_t)(e - p);
            while (L && (p[L - 1] == '\r' || p[L - 1] == ' ')) L--;
            if (L) c = catf(c, "void %.*s(void) {}\n", (int)L, p);
        }
        char *cf = fmtdup("%s/stub.c", dir);
        writeAll(cf, c, strlen(c));
        /* 맥: 실행 때는 .app/Contents/Frameworks 의 진짜 SDL2 */
        char *cmd =
            mac ? fmtdup(
                      "%s cc -target %s -shared -fPIC -O0 -w -Wl,-install_name,@rpath/SDL2.framework/Versions/A/SDL2 -o \"%s\" \"%s\"",
                      zig, tg, so, cf)
                : fmtdup("%s cc -target %s -shared -fPIC -O0 -w -Wl,-soname,libSDL2-2.0.so.0 -o \"%s\" \"%s\"", zig, tg,
                         so, cf);
        remove(so);
        if (run(cmd) || !isFile(so)) die("링크용 SDL2 를 만들지 못했습니다 (위 메시지를 확인하세요)");
        writeAll(kp, key, strlen(key));
        free(c);
        free(cf);
        free(cmd);
    }
    free(kb);
    free(kp);
    free(key);
    free(syms);
    free(list);
    free(dir);
    return so;
}

/* 리눅스 대상의 SDL2 머리 파일: SDK 의 runtime/linux/include/SDL2 (tools/linux/sdl-headers.sh 가 만든 것) */
static char *linuxSdlInc(const char *rt) {
    /* 맥: SDL 공식 맥 판의 머리 파일 */
    if (IS_MAC(TARGET)) {
        char *m = fmtdup("%s/mac/include/SDL2", rt), *mf = fmtdup("%s/SDL.h", m);
        int ok = isFile(mf);
        free(mf);
        if (ok) return m;
        free(m);
    }
    char *p = fmtdup("%s/linux/include/SDL2", rt), *f = fmtdup("%s/SDL.h", p);
    int ok = isFile(f);
    free(f);
    if (ok) return p;
    die("SDL2 머리 파일이 없습니다 (%s) — JDH 를 다시 설치해 주세요", p);
    return NULL;
}

/* 컴파일러 1단계 (runtime/src/cgen.c) — 숫자만 쓰는 값 함수를 C 로 바꿔 실행기와 함께 컴파일
 *   CFN_PATH = build/jdh/cfn.c (실행기의 --cgen 이 만든 것) — 있으면 cfn_none.c 대신 넣음 · 실행기를 다시 쓰는
 *     열쇠에도 그 내용이 들어감
 *   jdh build exe: 기본으로 켬 (--interp = 끔) · jdh run (Emulator 포함): --compile 이나 JDH_COMPILE=1 일 때만 (고칠
 *     때마다 다시 컴파일하지 않게) */
static const char *CFN_PATH;
static int CFN_OFF;

static char *cfnFile(const char *pd) { return fmtdup("%s/build/jdh/cfn.c", pd); }

static int cfnHas(const char *p) { /* 컴파일된 함수 · 몸통 (2단계) 이 하나라도 있는 cfn.c */
    size_t n;
    unsigned char *b = isFile(p) ? readAll(p, &n) : NULL;
    if (!b) return 0;
    char *z = malloc(n + 1);
    memcpy(z, b, n);
    z[n] = 0;
    int r =
        !strstr(z, "const int JBC_N = 0;") || (strstr(z, "const int JBC_NB = ") && !strstr(z, "const int JBC_NB = 0;"));
    free(z);
    free(b);
    return r;
}

/* 지금 코드로 cfn.c 를 다시 만듦 (gen = 이 PC 에서 돌릴 수 있는 실행기) — 내용이 바뀌었으면 1 */
static int cfnRegen(const char *pd, const char *gen, const char *mainArg) {
    char *cf = cfnFile(pd), *nf = fmtdup("%s.new", cf);
    remove(nf);
    char *mo = mainArg ? fmtdup(" --main \"%s\"", mainArg) : xdup("");
    char *cmd = fmtdup("\"%s\" --no-box%s --cgen \"%s\" \"%s\"", gen, mo, nf, pd);
    int r = run(cmd);
    free(cmd);
    free(mo);
    if (r || !isFile(nf)) {
        printf("  ⚠ 컴파일러: 값 함수를 C 로 바꾸지 못해 모두 실행기가 해석합니다\n");
        remove(nf);
        int had = isFile(cf);
        remove(cf);
        free(cf);
        free(nf);
        return had;
    }
    size_t a = 0, b = 0;
    unsigned char *x = isFile(cf) ? readAll(cf, &a) : NULL, *y = readAll(nf, &b);
    int same = x && y && a == b && !memcmp(x, y, a);
    if (!same) {
        remove(cf);
        rename(nf, cf);
    } else remove(nf);
    free(x);
    free(y);
    free(cf);
    free(nf);
    return !same;
}

/* (3단계) 컴파일된 코드 준비: 이 PC 에서 도는 실행기 (run-base) 로 cfn.c 를 만듦 — 다른 OS 대상 (--target) 이면 잠깐
 *   이 PC 대상으로 바꿔 만든 뒤 되돌림
 *   (cfn.c 는 OS 와 무관한 C · 숫자는 16진 실수로 적어 어느 libc 로 만들어도 글자가 같음 · 해시가 다르면 실행기가
 *     해석하므로 안전) · 돌려줌 = cfn.c (없으면 NULL) */
static int cmdBuildExe(const char *proj, const char *outPath, int console, const char *keepBase);

/* 이 PC 에서 도는 대상 (jdh run · check · --cgen) */
static int thisTarget(void) {
#ifdef _WIN32
    return TG_WIN;
#elif defined(__APPLE__) && defined(__aarch64__)
    return TG_MAC_ARM64;
#elif defined(__APPLE__)
    return TG_MAC_X64;
#elif defined(__aarch64__)
    return TG_LINUX_ARM64;
#else
    return TG_LINUX_X64;
#endif
}

static char *cfnPrep(const char *pd) {
    int sv = TARGET;
    TARGET = thisTarget();
    if (sv != TARGET) printf("  다른 OS 대상 — 이 PC 용 실행기로 먼저 컴파일한 뒤 대상용으로 만듭니다\n");
    char *cf = cfnFile(pd), *base = fmtdup("%s/build/jdh/run-base%s", pd, EXT()), *rd = fmtdup("%s/build/jdh/run", pd);
    mkdirs(rd);
    char *tmp = fmtdup("%s/%s%s", rd, projName(pd), EXT());
    CFN_PATH = cfnHas(cf) ? cf : NULL;
    cmdBuildExe(pd, tmp, 1, base);
    cfnRegen(pd, base, NULL);
    CFN_PATH = NULL;
    TARGET = sv;
    free(base);
    free(rd);
    free(tmp);
    if (cfnHas(cf)) return cf;
    printf("  컴파일할 값 함수가 없어 모두 실행기가 해석합니다\n");
    free(cf);
    return NULL;
}

static unsigned cfnHash(const char *p) {
    size_t n;
    unsigned char *b = readAll(p, &n);
    unsigned h = 2166136261u;
    for (size_t i = 0; b && i < n; i++) {
        h ^= b[i];
        h *= 16777619u;
    }
    free(b);
    return h;
}

/* 프로젝트 아이콘: project.jbs 의  icon = 폴더/그림.png (또는 .ico)  — 프로젝트 폴더 안의 파일 · 없으면 예전처럼
 *   icon.ico (EXE) · icon.png (HTML · APK)
 *   kind 0 = ICO 가 필요 (EXE: PNG 면 PNG 를 담은 ICO 로 감쌈 · Windows Vista 이후) · 1 = PNG 가 필요 (APK: ICO 면
 *     안의 PNG 칸을 꺼냄) · 2 = 아무거나 (HTML 파비콘) · *isPng = 돌려준 것이 PNG 인지 · *from = 쓴 파일 (안내용) */
static int pngWH(const unsigned char *b, size_t n, int *w, int *h) {
    if (n < 24 || memcmp(b, "\x89PNG", 4)) return 0;
    *w = b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19];
    *h = b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23];
    return 1;
}

static int isIco(const unsigned char *b, size_t n) { return n >= 6 && !b[0] && !b[1] && b[2] == 1 && !b[3]; }

static char *projField(const char *pd, const char *key);

static unsigned char *projIcon(const char *pd, int kind, size_t *len, int *isPng, char **from) {
    char *f = projField(pd, "icon");
    unsigned char *b = NULL;
    size_t n = 0;
    *isPng = 0;
    *from = NULL;
    if (f && *f) {
        if (strstr(f, "..") || f[0] == '/' || f[0] == '\\' || strchr(f, ':'))
            die("project.jbs 의 icon 은 프로젝트 폴더 안의 파일입니다 (받은 값: %s)", f);
        char *ip = fmtdup("%s/%s", pd, f);
        b = readAll(ip, &n);
        free(ip);
        if (!b) die("project.jbs 의 icon 파일이 없습니다: %s", f);
        int w, h;
        if (!pngWH(b, n, &w, &h) && !isIco(b, n)) die("아이콘은 PNG 나 ICO 그림만 씁니다: %s", f);
        *from = f;
    } else {
        free(f);
        const char *nm = kind == 0 ? "icon.ico" : "icon.png";
        char *ip = fmtdup("%s/%s", pd, nm);
        b = readAll(ip, &n);
        free(ip);
        if (!b) return NULL;
        *from = xdup(nm);
    }
    int w, h, png = pngWH(b, n, &w, &h);
    if (kind == 0 && png) { /* PNG → ICO (PNG 칸 하나 · 256 이상은 0 = 256) */
        unsigned char *o = malloc(n + 22);
        if (!o) die("메모리가 모자랍니다");
        memset(o, 0, 22);
        o[2] = 1;
        o[4] = 1;
        o[6] = (unsigned char)(w >= 256 ? 0 : w);
        o[7] = (unsigned char)(h >= 256 ? 0 : h);
        o[10] = 1;
        o[12] = 32;
        o[14] = (unsigned char)(n & 255);
        o[15] = (unsigned char)(n >> 8 & 255);
        o[16] = (unsigned char)(n >> 16 & 255);
        o[17] = (unsigned char)(n >> 24 & 255);
        o[18] = 22;
        memcpy(o + 22, b, n);
        free(b);
        *len = n + 22;
        return o;
    }
    if (kind == 1 && !png) { /* ICO → 안의 가장 큰 PNG 칸 */
        int cnt = b[4] | b[5] << 8;
        size_t bo = 0, bn = 0;
        int bw = -1;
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
        if (bw < 0) {
            printf("  ⚠ %s 에 PNG 칸이 없어 APK 는 기본 아이콘을 씁니다 (PNG 로 된 아이콘을 쓰십시오)\n", *from);
            free(b);
            return NULL;
        }
        unsigned char *o = malloc(bn);
        memcpy(o, b + bo, bn);
        free(b);
        *len = bn;
        *isPng = 1;
        return o;
    }
    *isPng = png;
    *len = n;
    return b;
}

typedef struct {
    unsigned char *b;
    size_t n, cap;
} Bb; /* 바이트 버퍼 */

static void bbPut(Bb *o, const void *p, size_t n) {
    if (o->n + n > o->cap) {
        o->cap = (o->n + n) * 2 + 64;
        o->b = realloc(o->b, o->cap);
        if (!o->b) die("메모리가 부족합니다");
    }
    memcpy(o->b + o->n, p, n);
    o->n += n;
}

static void bbU8(Bb *o, unsigned v) {
    unsigned char c = (unsigned char)v;
    bbPut(o, &c, 1);
}

static void bbU16(Bb *o, unsigned v) {
    unsigned char c[2] = {(unsigned char)v, (unsigned char)(v >> 8)};
    bbPut(o, c, 2);
}

static void bbU32(Bb *o, uint32_t v) {
    unsigned char c[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16),
                          (unsigned char)(v >> 24)};
    bbPut(o, c, 4);
}

static void bbU64(Bb *o, uint64_t v) {
    bbU32(o, (uint32_t)v);
    bbU32(o, (uint32_t)(v >> 32));
}

static void bbBb(Bb *o, const Bb *x) { bbPut(o, x->b, x->n); }

static void put32at(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static uint32_t crc32b(const unsigned char *p, size_t n) {
    static uint32_t T[256];
    static int ok;
    if (!ok) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            T[i] = c;
        }
        ok = 1;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = T[(c ^ p[i]) & 255] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
