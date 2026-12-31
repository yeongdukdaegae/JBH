/* j08_exe.c — jdh build exe · jdh run
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* Dev. 의 저장 검사: 실행기 (base) 만 준비하고 프로젝트는 붙이지 않음 (폴더를 바로 검사) · 2 = 컴파일이 필요하면 하지
 * 않고 3 을 돌려줌 */
static int BASE_ONLY;

static int cmdBuildExe(const char *projArg, const char *outArg, int console, const char *base) {
    const char *pd = projDir(projArg);
    if (TARGET == TG_MAC && !MAC_SLICE) { /* universal: arm64 · x64 를 따로 컴파일 → fat 하나로 → .app */
        char *bdm = fmtdup("%s/build/jdh/mac", pd);
        mkdirs(bdm);
        char *a = fmtdup("%s/slice-arm64", bdm), *x = fmtdup("%s/slice-x64", bdm), *u = fmtdup("%s/universal", bdm);
        MAC_SLICE = 1;
        printf("  맥 universal — arm64 (Apple 칩) 부터\n");
        TARGET = TG_MAC_ARM64;
        cmdBuildExe(projArg, a, console, NULL);
        printf("  맥 universal — x64 (인텔)\n");
        TARGET = TG_MAC_X64;
        cmdBuildExe(projArg, x, console, NULL);
        MAC_SLICE = 0;
        TARGET = TG_MAC;
        macFat(a, x, u);
        const char *ra = getenv("JDH_RUNTIME");
        char *sdk0 = sdkDir();
        char *rt0 = ra && *ra ? xdup(ra) : fmtdup("%s/runtime", sdk0 ? sdk0 : ".");
        if (codeUsesPython(pd)) {
            char *pyd = fmtdup("%s/python-unix", sdk0 ? sdk0 : "."), *z = fmtdup("%s/common/lib/python313.zip", pyd),
                 *t1 = fmtdup("%s/mac-arm64", pyd), *t2 = fmtdup("%s/mac-x64", pyd);
            if (isFile(z) && isDir(t1) && isDir(t2)) {
                pyBundleSet(pyd);
                printf("  Use python — SDK 의 파이썬 (arm64 + x64) 을 앱에 같이 넣습니다\n");
            }
            free(z);
            free(t1);
            free(t2);
        }
        char *nm = projName(pd), *o = outArg ? xdup(outArg) : fmtdup("%s/%s-mac.zip", pd, nm);
        macPackage(pd, rt0, u, o);
        free(a);
        free(x);
        free(u);
        free(bdm);
        free(nm);
        free(o);
        free(rt0);
        return 0;
    }
    char *home = homeDir(), *sdk = sdkDir();
    if (!sdk) die("jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
    const char *rte = getenv("JDH_RUNTIME"), *sdle = getenv("JDH_SDL");
    char *rt = rte && *rte ? xdup(rte) : fmtdup("%s/runtime", sdk),
         *sdl = sdle && *sdle ? xdup(sdle) : fmtdup("%s/SDL2", sdk);
    char *rtsrc = fmtdup("%s/src", rt);
    if (!isDir(rtsrc)) die("실행기 소스가 없습니다: %s — JDH 를 다시 설치해 주세요", rtsrc);
    (void)home;
    char *bd = fmtdup("%s/build/jdh", pd);
    mkdirs(bd);
    /* 1. 라이브러리 풀기 · 잇는 표 만들기 */
    int nj;
    char **jbx = jbxUsed(pd, &nj);
    for (int li = 0; li < nj; li++) {
        char *full = fmtdup("%s/%s", pd, jbx[li]);
        free(jbx[li]);
        jbx[li] = full;
    }
    {
        int ns;
        SrcLib *sl = srcLibs(pd, &ns, 1); /* C · C++ · C# 하위 언어 → 구운 .jbx 도 같이 */
        for (int k = 0; k < ns; k++) {
            jbx = realloc(jbx, sizeof(char *) * (nj + 1));
            jbx[nj++] = xdup(sl[k].jbx);
        }
    }
    /* Locmitt 의 코드 교환 (WebRTC): 프로젝트가 Use Locmitt 을 쓰면 SDK 의 runtime/rtc (libdatachannel · libjuice ·
     * usrsctp · mbedTLS) 를 붙임 */
    int useRtc = 0;
    char *rtcInc = fmtdup("%s/rtc/include", rt), *rtcLib = fmtdup("%s/rtc/lib", rt);
    /* 대상마다 따로 컴파일한 것 */
    if (TARGET != TG_WIN) {
        free(rtcLib);
        rtcLib = fmtdup("%s/rtc/lib-%s", rt, TARGET == TG_LINUX_ARM64 ? "linux-arm64" : "linux-x64");
    }
    if (codeUsesLocmitt(pd) && IS_MAC(TARGET)) {
        if (!MAC_SLICE || TARGET == TG_MAC_ARM64)
            printf(
                "  ⚠ 맥 판에는 아직 WebRTC 라이브러리가 없어 Locmitt 의 코드 교환 (lm.offer · answer · accept) 을 쓸 수 없습니다 — 일련번호 (lm.host · join) 는 됨\n");
    } else if (codeUsesLocmitt(pd)) {
        char *probe = fmtdup("%s/libdatachannel.a", rtcLib);
        useRtc = isFile(probe);
        free(probe);
        if (!useRtc)
            printf(
                "  ⚠ WebRTC 라이브러리가 없어 (%s) 이 EXE 에서는 Locmitt 의 코드 교환 (lm.offer · answer · accept) 을 쓸 수 없습니다 — 일련번호 (lm.host · join) 는 됨\n",
                rtcLib);
    }
    /* Use python: .py 를 게임 파일로 · 내보내는 EXE 에는 SDK 의 python/ (Windows 용 embeddable) 도 같이 (jdh run 은
     * JDH_PYHOME 으로 SDK 의 것을 바로 씀) */
    if (codeUsesPython(pd)) {
        pyModules(pd, &PY_MODS);
        KEEP_PY = 1;
        printf(
            "  Use python — 모듈 %d 개 (Use 한 .py + import 하는 프로젝트 .py) 만 넣습니다 · 그 밖의 .py (서버 쪽 등) 는 넣지 않음\n",
            PY_MODS.n);
        for (int i = 0; i < PY_MODS.n; i++) printf("    · %s\n", PY_MODS.path[i]);
        char *pyd = fmtdup("%s/%s", sdk, TARGET == TG_WIN ? "python" : "python-unix");
        if (TARGET != TG_WIN) {
            char *z = fmtdup("%s/common/lib/python313.zip", pyd), *t = fmtdup("%s/%s", pyd, pyTargetDir(TARGET));
            if (!isFile(z) || !isDir(t)) {
                free(pyd);
                pyd = fmtdup("%s/python-unix/%s", sdk, pyTargetDir(TARGET));
                PY_MISS = 1;
            }
            free(z);
            free(t);
        }
        if (PY_MISS)
            printf(
                "  ⚠ 같이 넣을 파이썬이 없어 (%s) 실행하는 PC 에 깔린 파이썬 (libpython3) 을 씁니다 — JDH 를 다시 설치하면 넣을 수 있습니다\n",
                pyd);
        else if (!isDir(pyd))
            printf(
                "  ⚠ 파이썬이 없어 (%s) Use python 이 실행 때 「파이썬을 찾지 못했습니다」 오류가 납니다 — JDH 를 다시 설치해 주세요\n",
                pyd);
        else if (MAC_SLICE) {
        } /* 파이썬은 .app 을 묶을 때 (두 CPU 것 모두) */
        else if (!base) {
            pyBundleSet(pyd);
            printf("  Use python — SDK 의 파이썬을 실행 파일에 같이 넣습니다\n");
        } else {
#ifdef _WIN32
            /* 빈 값 = 없음 */
            {
                const char *ph = getenv("JDH_PYHOME");
                if (!ph || !*ph) {
                    char *e = fmtdup("JDH_PYHOME=%s", pyd);
                    _putenv(e);
                }
            }
#else
            {
                const char *ph = getenv("JDH_PYHOME");
                if (!ph || !*ph) setenv("JDH_PYHOME", pyd, 1);
            }
#endif
        }
    }
    int useJs = codeUsesJs(pd);
    if (useJs) {
        jsModules(pd, &JS_MODS);
        KEEP_JS = 1;
        printf(
            "  Use js — JS 엔진 (QuickJS) 을 실행기에 같이 넣고, .js %d 개 (Use js · 흐름 · 그 파일들이 import 하는 것) 를 넣습니다\n",
            JS_MODS.n);
        for (int i = 0; i < JS_MODS.n; i++) printf("    · %s\n", JS_MODS.path[i]);
    }
    char *key = NULL;
    /* 실행기를 다시 쓸 수 있는지: JDH 버전 · SDK 위치 · 라이브러리 (이름 · 크기 · 고친 때) · WebRTC 가 같으면 */
    if (base) {
        key = fmtdup("jdh %s\nsdk %s\n%s\nrtc %d\njs %d\ntarget %d\n", JDH_VERSION, sdk, console ? "console" : "window",
                     useRtc, useJs, TARGET);
        if (CFN_PATH) key = catf(key, "cfn %08x\n", cfnHash(CFN_PATH));
        for (int li = 0; li < nj; li++) {
            struct stat st;
            if (!stat(jbx[li], &st))
                key = catf(key, "%s %lld %lld\n", jbx[li], (long long)st.st_size, (long long)st.st_mtime);
        }
        char *kp = fmtdup("%s.key", base);
        size_t kl = 0;
        unsigned char *kb = isFile(kp) && isFile(base) ? readAll(kp, &kl) : NULL;
        if (kb && kl == strlen(key) && !memcmp(kb, key, kl)) {
            if (BASE_ONLY) {
                if (TARGET == TG_WIN) csCopyDlls(base);
                free(kb);
                free(kp);
                return 0;
            }
            char *out = outArg ? xdup(outArg) : fmtdup("%s/%s%s", pd, projName(pd), EXT());
            remove(out);
            copyFile(base, out);
            if (IS_MAC(TARGET)) {
                char *jp = fmtdup("%s.jbp", out);
                macPayloadFile(jp, pd);
                free(jp);
            } else appendPayload(out, pd);
#ifndef _WIN32
            chmod(out, 0755);
#endif
            printf("✔ 실행기는 그대로 · 프로젝트 파일만 새로 붙였습니다: %s\n", out);
            if (TARGET == TG_WIN) csCopyDlls(out);
            free(kb);
            free(kp);
            return 0;
        }
        free(kb);
        free(kp);
        if (BASE_ONLY == 2) return 3;
    }
    char **objsrc = NULL;
    int *objlib = NULL;
    int nobj = 0;
    char *genp = genExtTable(bd, jbx, nj, &objsrc, &objlib, &nobj);
    if (getenv("JDH_GEN_ONLY")) {
        printf("✔ 표를 만들었습니다: %s\n", genp);
        return 0;
    }
    /* 2. 컴파일: 라이브러리 C (라이브러리마다 이름을 구분) → 실행기 + 표 + 라이브러리 */
    char *zig = zigCmd();
    /* glibc 2.28 = Debian 10 · Ubuntu 18.10 · RHEL 8 부터 */
    const char *tgn = TARGET == TG_WIN           ? "x86_64-windows-gnu"
                      : TARGET == TG_MAC_ARM64   ? "aarch64-macos.11.0"
                      : TARGET == TG_MAC_X64     ? "x86_64-macos.11.0"
                      : TARGET == TG_LINUX_ARM64 ? "aarch64-linux-gnu.2.28"
                                                 : "x86_64-linux-gnu.2.28";
    char *tgs = fmtdup("-target %s", tgn);
    const char *tg = tgs;
    char *objs = xdup("");
    for (int q = 0; q < nobj; q++) {
        char *o = fmtdup("%s/x%d_%d.o", bd, objlib[q], q);
        /* C++ 는 zig c++ (libc++ 헤더) */
        char *cmd = fmtdup("%s %s %s -O2 -c -Wall -Wno-unused-function -DJDH_LIB=x%d -I\"%s\" -o \"%s\" \"%s\"", zig,
                           endsWith(objsrc[q], ".cpp") ? "c++" : "cc", tg, objlib[q], sdk, o, objsrc[q]);
        if (run(cmd)) die("라이브러리의 C 구현을 컴파일하지 못했습니다: %s", objsrc[q]);
        objs = catf(objs, " \"%s\"", o);
        free(cmd);
    }
    char *name = projName(pd);
    char *out = outArg ? xdup(outArg) : fmtdup("%s/%s%s", pd, name, EXT());
    char *macOut = NULL; /* 맥: 실행기만 여기 컴파일 → .app 으로 묶음 (base · 조각 빼고) */
    if (IS_MAC(TARGET) && !MAC_SLICE && !base) {
        macOut = outArg ? xdup(outArg) : fmtdup("%s/%s-mac.zip", pd, name);
        free(out);
        char *md = fmtdup("%s/mac", bd);
        mkdirs(md);
        out = fmtdup("%s/runner", md);
        free(md);
    }
    char *srcs = xdup("");
    DIR *sd = opendir(rtsrc);
    struct dirent *se;
    int nrt = 0;
    while (sd && (se = readdir(sd)))
        if (endsWith(se->d_name, ".c") && strcmp(se->d_name, "ext_none.c") && strncmp(se->d_name, "wasm", 4) &&
            !(CFN_PATH && !strcmp(se->d_name, "cfn_none.c"))) /* wasm*.c = HTML · APK 판 (runtime/wasm) */ {
            srcs = catf(srcs, " \"%s/%s\"", rtsrc, se->d_name);
            nrt++;
        }
    if (sd) closedir(sd);
    if (!nrt) die("실행기 소스가 비어 있습니다: %s", rtsrc);
    if (CFN_PATH) {
        srcs = catf(srcs, " \"%s\"", CFN_PATH);
        printf("  컴파일된 값 함수를 같이 넣습니다 (%s)\n", CFN_PATH);
    }
    char *sdla = NULL, *sdlInc = NULL;
    if (TARGET == TG_WIN) {
        sdla = fmtdup("%s/lib/libSDL2.a", sdl);
        sdlInc = fmtdup("%s/include/SDL2", sdl);
        if (!isFile(sdla)) die("SDL2 가 없습니다: %s — JDH 를 다시 설치해 주세요", sdla);
    } else {
        sdlInc = linuxSdlInc(rt);
        sdla = linuxSdlStub(zig, tgn, rt, bd);
    }
    /* 아이콘 · 고해상도 화면 설정 (리소스 · Windows 만): 프로젝트 폴더에 icon.ico 가 있으면 그것을, 없으면 기본 아이콘 */
    char *rcarg = xdup("");
    if (TARGET == TG_WIN) {
        char *mf = fmtdup("%s/win/app.manifest", rt), *di = fmtdup("%s/win/icon.ico", rt), *pi = NULL;
        /* project.jbs 의 icon = … (PNG · ICO) · 없으면 icon.ico */
        size_t ml, il;
        int ipng;
        unsigned char *mb = isFile(mf) ? readAll(mf, &ml) : NULL, *ib = projIcon(pd, 0, &il, &ipng, &pi);
        const char *ic = ib ? pi : di;
        if (!ib && isFile(di)) ib = readAll(di, &il);
        if (mb && ib) {
            if (!isIco(ib, il)) die("아이콘 파일이 .ico 형식이 아닙니다: %s", ic);
            char *p1 = fmtdup("%s/app.manifest", bd), *p2 = fmtdup("%s/icon.ico", bd), *p3 = fmtdup("%s/app.rc", bd);
            const char *rc = "1 24 \"app.manifest\"\n1 ICON \"icon.ico\"\n";
            writeAll(p1, mb, ml);
            writeAll(p2, ib, il);
            writeAll(p3, rc, strlen(rc));
            free(rcarg);
            rcarg = fmtdup(" \"%s\"", p3);
            if (pi) printf("  아이콘: 프로젝트의 %s\n", pi);
            else printf("  아이콘: 기본 아이콘\n");
        } else printf("  ⚠ 아이콘 · 화면 설정 파일이 없어 넣지 않았습니다 (%s/win) — JDH 를 다시 설치해 주세요\n", rt);
    }
    remove(out);
    const char *cout = base ? base : out; /* 실행기를 둘 곳 (base 면 나중에 다시 씀) */
    if (base) remove(base);
    printf("  실행기를 컴파일합니다 (처음에는 1분쯤 걸릴 수 있습니다)…\n");
    /* C++ 가 있으면 libc++ 와 같이 링크 (libdatachannel 도 C++) */
    int anyCpp = useRtc;
    for (int q = 0; q < nobj; q++)
        if (endsWith(objsrc[q], ".cpp")) anyCpp = 1;
    char *rtcArg = useRtc ? fmtdup(" -DJB_RTC -I\"%s\"", rtcInc) : xdup("");
    if (useJs) rtcArg = catf(rtcArg, " -DJB_JS");
    /* js.c · qjs_*.c (QuickJS) */
    if (TARGET == TG_WIN && !console)
        rtcArg =
            catf(rtcArg,
                 /* zig 가 -mwindows 를 무시해 콘솔 EXE 가 됨 → 혼자 쓰는 콘솔 (더블클릭) 이면 실행기가 바로 닫음 */
                 " -DJB_HIDECON");
    char *rtcLibs =
        useRtc
            ? fmtdup(
                  " \"%s/libdatachannel.a\" \"%s/libjuice.a\" \"%s/libusrsctp.a\" \"%s/libmbedtls.a\" \"%s/libmbedx509.a\" "
                  "\"%s/libmbedcrypto.a\" -liphlpapi -lbcrypt",
                  rtcLib, rtcLib, rtcLib, rtcLib, rtcLib, rtcLib)
            : xdup("");
    if (useRtc) printf("  WebRTC (Locmitt 의 코드 교환) 를 같이 붙입니다\n");
    if (TARGET != TG_WIN && useRtc) {
        free(rtcLibs);
        rtcLibs = fmtdup(
            " \"%s/libdatachannel.a\" \"%s/libjuice.a\" \"%s/libusrsctp.a\" \"%s/libmbedtls.a\" \"%s/libmbedx509.a\" \"%s/libmbedcrypto.a\"",
            rtcLib, rtcLib, rtcLib, rtcLib, rtcLib, rtcLib);
    }
    char macRp[4200] = ""; /* 맥 jdh run (.app 이 아님): SDK 의 runtime/mac/SDL2.framework 를 찾게 */
#ifndef _WIN32
    if (IS_MAC(TARGET) && !macOut && !MAC_SLICE) {
        char ab[4096];
        if (realpath(rt, ab)) snprintf(macRp, sizeof macRp, " -Wl,-rpath,\"%s/mac\"", ab);
    }
#endif
    char *cmd =
        TARGET == TG_WIN
            ? fmtdup(
                  "%s %s %s -O2 -s %s -w%s -I\"%s/vendor\" -I\"%s\" -I\"%s\" -I\"%s\" -D_REENTRANT -DSDL_MAIN_HANDLED -o "
                  "\"%s\"%s \"%s\"%s%s \"%s\"%s -lm -lpthread -lcomdlg32 -lsetupapi -lcfgmgr32 -lwinmm -limm32 -lversion "
                  "-lole32 -loleaut32 -lgdi32 -luuid -lshell32 -luser32 -ladvapi32 -lwinhttp -lws2_32 -lsecur32 "
                  "-lcrypt32 -lncrypt",
                  zig, anyCpp ? "c++" : "cc", tg, console ? "-mconsole" : "-mwindows", rtcArg, rt, sdlInc, rtsrc, sdk,
                  cout, srcs, genp, objs, rcarg, sdla, rtcLibs)
        : IS_MAC(TARGET)
            ? fmtdup(
                  "%s %s %s -O2 -w%s -I\"%s/vendor\" -I\"%s\" -I\"%s\" -I\"%s\" -D_REENTRANT -o \"%s\"%s \"%s\"%s \"%s\"%s -lm "
                  /* 맥: SDL2 = .app/Contents/Frameworks · 링커가 ad-hoc 서명 */
                  "-lpthread -Wl,-rpath,@executable_path/../Frameworks -Wl,-rpath,@executable_path%s",
                  zig, anyCpp ? "c++" : "cc", tg, rtcArg, rt, sdlInc, rtsrc, sdk, cout, srcs, genp, objs, sdla, rtcLibs,
                  macRp)
            /* 리눅스: SDL2 · OpenSSL · 파이썬은 실행 때 그 PC 의 것 */
            : fmtdup(
                  "%s %s %s -O2 -s -w%s -I\"%s/vendor\" -I\"%s\" -I\"%s\" -I\"%s\" -D_REENTRANT -o \"%s\"%s \"%s\"%s \"%s\"%s -lm -lpthread -ldl",
                  zig, anyCpp ? "c++" : "cc", tg, rtcArg, rt, sdlInc, rtsrc, sdk, cout, srcs, genp, objs, sdla,
                  rtcLibs);
    if (run(cmd) || !isFile(cout)) die("실행 파일을 만들지 못했습니다 (위 메시지를 확인하세요)");
    /* 링커가 EXE 옆에 남기는 가져오기 .lib (GPU 선택 표시 내보내기 때문 · 실행에 필요 없음) 지우기 */
    if (TARGET == TG_WIN) {
        char *dir = xdup(cout);
        char *sl = (char *)baseName(dir);
        if (sl > dir) sl[-1] = 0;
        else strcpy(dir, ".");
        DIR *d = opendir(dir);
        struct dirent *e;
        if (d) {
            while ((e = readdir(d))) {
                if (!endsWith(e->d_name, ".lib")) continue;
                char *lp = fmtdup("%s/%s", dir, e->d_name);
                size_t ln;
                unsigned char *lb = readAll(lp, &ln);
                int imp = lb && ln > 8 && !memcmp(lb, "!<arch>", 7) && hasBytes(lb, ln, "__IMPORT_DESCRIPTOR_") &&
                          hasBytes(lb, ln, "NvOptimusEnablement");
                free(lb);
                if (imp) remove(lp);
                free(lp);
            }
            closedir(d);
        }
        free(dir);
    }
    if (base) {
        char *kp = fmtdup("%s.key", base);
        writeAll(kp, key, strlen(key));
        free(kp);
        if (BASE_ONLY) {
            if (TARGET == TG_WIN) csCopyDlls(base);
            return 0;
        }
        copyFile(base, out);
    }
    if (IS_MAC(TARGET)) { /* 맥: 프로젝트는 실행 파일 밖 (서명 보존) */
#ifndef _WIN32
        chmod(out, 0755);
#endif
        if (MAC_SLICE) return 0;
        if (macOut) {
            macPackage(pd, rt, out, macOut);
            return 0;
        }
        char *jp = fmtdup("%s.jbp", out);
        macPayloadFile(jp, pd);
        free(jp);
        printf("✔ 만들었습니다: %s (%s)\n", out, targetName());
        return 0;
    }
    /* 3. 프로젝트 붙이기 */
    appendPayload(out, pd);
#ifndef _WIN32
    chmod(out, 0755);
#endif
    size_t total;
    unsigned char *b = readAll(out, &total);
    free(b);
    printf("✔ 만들었습니다: %s (%.1f MB · %s)\n", out, total / 1048576.0, targetName());
    if (TARGET == TG_WIN) csCopyDlls(out);
    return 0;
}

/* jdh run [프로젝트] — main 을 실행 (프로젝트의 run.bat 이 부름)
 *   콘솔 판 실행기를 build/jdh/run-base.exe 에 두고 (라이브러리가 바뀔 때만 다시 컴파일) 프로젝트를 붙여
 *     build/jdh/run/<이름>.exe 로 실행
 *   print 는 이 창에 나옴 · 서버처럼 계속 도는 프로그램은 Ctrl+C 로 끝냄 · 돌려주는 값 = 프로그램의 종료 코드 */
static char *projField(const char *pd, const char *key);
static int pyFlowFile(const char *pd, const char *rel);
static int jsFlowFile(const char *pd, const char *rel);

/* main 이 JB 가 아닌 서버 (server.js · server.py · server.php) — jdh run 은 node · python · php 로 돌림 · jdh check
 * 는 건너뜀 */
static const char *nonJbMain(const char *pd, const char *mainArg) {
    const char *m = mainArg ? mainArg : projField(pd, "main");
    if (m && (endsWith(m, ".py") || endsWith(m, ".js") || endsWith(m, ".mjs"))) {
        char *r = xdup(m);
        char *q = r;
        while (q[0] == '.' && q[1] == '/') q += 2;
        int fl;
        /* 서버 프로젝트 (server.bat · server.sh) 의 .py · .js = 서버 (JawHelper 를 쓰면 게임) */
        if (isServerProj(pd)) {
            char *fp = fmtdup("%s/%s", pd, q), *t = (char *)readAll(fp, NULL);
            fl = t && strstr(t, "JawHelper");
            free(t);
            free(fp);
        } else fl = pyFlowFile(pd, q) || jsFlowFile(pd, q);
        /* JawHelper 를 쓰는 .py = 게임의 시작 파일 (흐름) */
        free(r);
        if (fl) return NULL;
    } /* JawHelper 를 쓰는 .js 도 */
    return m && (endsWith(m, ".js") || endsWith(m, ".mjs") || endsWith(m, ".cjs") || endsWith(m, ".py") ||
                 endsWith(m, ".php"))
               ? m
               : NULL;
}

/* 파이썬 서버를 JDH 의 파이썬으로: 서버와 그것이 import 하는 프로젝트 .py 가 쓰는 모듈이 모두 있으면 그대로 돌리고,
 * 없는 것이 있으면 97 로 끝냄 (→ 그 PC 의 파이썬) */
static const char *PYSRV =
    "import sys, os\n"
    /* 프로젝트의 __pycache__ 를 읽지 않음 — 소스와 다른 코드가 들어 있을 수 있음 (jdh lock 은 이 폴더를 비움) */
    "sys.pycache_prefix = os.path.join(os.getcwd(), 'build', 'jdh', 'pyc')\n"
    "import ast, runpy, importlib.util as iu\n"
    "f = sys.argv[1]; root = os.getcwd(); top = os.path.dirname(os.path.abspath(f))\n"
    "sys.path[:0] = [p for p in dict.fromkeys([top, root, os.path.join(root, 'lib', 'site')]) if os.path.isdir(p)]\n"
    "def lacks():\n"
    "    seen, todo = set(), [f]\n"
    "    while todo:\n"
    "        p = todo.pop()\n"
    "        if p in seen: continue\n"
    "        seen.add(p)\n"
    "        try: t = ast.parse(open(p, 'rb').read())\n"
    "        except Exception: continue\n"
    "        for n in ast.walk(t):\n"
    "            for m in ([a.name for a in n.names] if isinstance(n, ast.Import) "
    "else [n.module] if isinstance(n, ast.ImportFrom) and n.module and not n.level else []):\n"
    "                m = m.split('.')[0]\n"
    "                if m == 'multiprocessing' and os.name != 'nt': return m\n"
    "                try: s = iu.find_spec(m)\n"
    "                except Exception: s = None\n"
    "                if s is None: return m\n"
    "                o = os.path.abspath(s.origin or '')\n"
    "                if o.endswith('.py') and o.startswith(root + os.sep) and os.sep + 'site' + os.sep not in o: todo.append(o)\n"
    "if not os.environ.pop('JDH_PYSRV_FORCE', ''):\n"
    "    m = lacks()\n"
    "    if m: print('  ' + m + ' — JDH 의 파이썬으로는 쓸 수 없어 이 PC 에 깔린 파이썬으로 돌립니다', flush=True); sys.exit(97)\n"
    "sys.argv = sys.argv[1:]\n"
    "runpy.run_path(f, run_name='__main__')\n";
static int haveCmd(const char *name);

/* → 끝난 코드 · -2 = JDH 의 파이썬이 없거나 맞지 않음 */
static int runPyServer(const char *pd, const char *nj, int force) {
    char *sdk = sdkDir();
    if (!sdk) return -2;
    char *bd = fmtdup("%s/build/jdh", pd);
    mkdirs(bd);
    char *sp = fmtdup("%s/pysrv.py", bd);
    writeAll(sp, PYSRV, strlen(PYSRV));
#ifdef _WIN32
    char *ex = fmtdup("%s/python/python.exe", sdk);
    if (!isFile(ex)) return -2;
    for (char *q = ex; *q; q++)
        if (*q == '/') *q = '\\';
    _putenv(force ? "JDH_PYSRV_FORCE=1" : "JDH_PYSRV_FORCE=");
    _putenv("PYTHONUTF8=1");
    char *cmd = fmtdup("cd /d \"%s\" && \"%s\" -X utf8 build/jdh/pysrv.py \"%s\"", pd, ex, nj);
#else
    char *home = homeDir(), *ex = home ? fmtdup("%s/bin/jawbreaker", home) : NULL;
    char *z = fmtdup("%s/python-unix/common/lib/python313.zip", sdk), *py = fmtdup("%s/python-unix", sdk), ab[4096],
         ax[4096];
    if (!ex || !isFile(ex) || !isFile(z) || !realpath(py, ab) || !realpath(ex, ax)) return -2;
    setenv("JDH_PYHOME", ab, 1);
    if (force) setenv("JDH_PYSRV_FORCE", "1", 1);
    else unsetenv("JDH_PYSRV_FORCE");
    char *cmd = fmtdup("cd \"%s\" && \"%s\" --python build/jdh/pysrv.py \"%s\"", pd, ax, nj);
#endif
    int r = run(cmd);
#ifndef _WIN32
    unsetenv("JDH_PYHOME");
    unsetenv("JDH_PYSRV_FORCE");
    if (r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#endif
    return r == 97 || r == 96 ? -2 : r;
}

static int LOCKED; /* jdh.lock 이 있는 프로젝트 (lockGate) */
/* 미리보기 (--shot · --hide …) = 실행기에 그대로 · 실행 파일은 <이름>-preview.exe (▶ 실행과 안 부딪침) */
static int RUN_DEBUG;
static char RUN_PASS[1200];
static int RUN_PREVIEW;
static int RUN_COMPILE; /* --compile = 값 함수를 C 로 (컴파일러 1단계) */

static int cmdRun(const char *projArg, const char *mainArg) {
    const char *pd = projDir(projArg);
    const char *nj = nonJbMain(pd, mainArg);
    if (nj) { /* node · python · php 서버 프로젝트 */
        int py = endsWith(nj, ".py"), ph = endsWith(nj, ".php");
        printf("▶ %s %s\n", py ? "python" : ph ? "php" : "node", nj);
        fflush(stdout);
        if (py) {
            int r = runPyServer(pd, nj, LOCKED);
            if (r != -2) return r;
            if (LOCKED)
                die("잠긴 프로젝트의 서버는 JDH 에 든 파이썬으로만 돕니다 — JDH 를 다시 설치해 주세요 (sdk 의 python 이 없습니다)");
            /* 깔린 파이썬도 없음 → 없는 모듈의 오류를 그대로 보여 줌 */
            if (!haveCmd("python3") && !haveCmd("python") && !haveCmd("py")) {
                r = runPyServer(pd, nj, 1);
                if (r != -2) return r;
            }
        }
#ifdef _WIN32
        const char *pyx = py && system("where py >nul 2>nul") == 0 ? "py -3" : "python";
        char *cmd = fmtdup("cd /d \"%s\" && %s \"%s\"", pd, py ? pyx : ph ? "php" : "node", nj);
#else
        char *cmd = fmtdup("cd \"%s\" && %s \"%s\"", pd, py ? "python3" : ph ? "php" : "node", nj);
#endif
        int r = run(cmd);
#ifndef _WIN32
        if (r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#endif
        return r;
    }
    char *bd = fmtdup("%s/build/jdh/run", pd);
    mkdirs(bd);
    if (mainArg) { /* 같은 프로젝트의 다른 .jb (서버 server.jb 등) — 게임과 같이 돌 수 있게 실행 파일 이름을 따로 */
        char *mp = fmtdup("%s/%s", pd, mainArg);
        if (!endsWith(mainArg, ".jb") || !isFile(mp)) die("실행할 .jb 파일이 없습니다: %s", mainArg);
        free(mp);
    }
    char *tag = xdup(mainArg ? baseName(mainArg) : "");
    {
        size_t tl = strlen(tag);
        if (tl > 3) tag[tl - 3] = 0;
        for (char *q = tag; *q; q++)
            if (*q == ' ') *q = '_';
    }
    char *base = fmtdup("%s/build/jdh/run-base%s", pd, EXT()),
         *out = mainArg ? fmtdup("%s/%s-%s%s", bd, projName(pd), tag, EXT())
                        : fmtdup("%s/%s%s%s", bd, projName(pd), RUN_PREVIEW ? "-preview" : "", EXT());
    const char *jc = getenv("JDH_COMPILE");
    int comp = RUN_COMPILE || (jc && *jc && *jc != '0');
    char *cf = cfnFile(pd);
    if (comp && hostRuns()) CFN_PATH = cfnHas(cf) ? cf : NULL;
    cmdBuildExe(pd, out, 1, base);
    /* 값 함수가 바뀜 → 실행기를 다시 */
    if (comp && hostRuns() && cfnRegen(pd, base, mainArg)) {
        CFN_PATH = cfnHas(cf) ? cf : NULL;
        cmdBuildExe(pd, out, 1, base);
    }
    printf("▶ %s%s%s\n", out, mainArg ? "  · " : "", mainArg ? mainArg : "");
    /* --debug = 디버거 (JawBreaker Dev. 가 표준 입출력으로 다룸) */
    char *mopt =
        mainArg ? fmtdup(" --main \"%s\"%s", mainArg, RUN_DEBUG ? " --debug" : "") : xdup(RUN_DEBUG ? " --debug" : "");
    /* 오류는 이 창에만 (메시지 상자 없이) · 리눅스에서 Windows 대상이면 wine 으로 (시험용) */
    char *cmd = fmtdup("%s\"%s\" --no-box%s%s", hostRuns() ? "" : "wine ", out, mopt, RUN_PASS);
    int r = run(cmd);
#ifndef _WIN32
    if (r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#endif
    return r;
}

/* jdh check [프로젝트] — 실행하지 않고 검사만 (jdh run 과 같은 실행기 · 오류는 "✖ 파일:줄  메시지") */
