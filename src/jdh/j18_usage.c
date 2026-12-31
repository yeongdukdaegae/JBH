/* j18_usage.c — 도움말 · PortBreaker.exe
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void usage(void) {
    puts(
        "jdh " JDH_VERSION " — JawBreaker Development Helper\n"
        "\n"
        "  jdh version                      버전\n"
        "  jdh new project <이름>           빈 프로젝트 폴더 만들기\n"
        "  jdh new server <이름> [jb|node|python|php]  서버 프로젝트 (server.bat · 리눅스는 server.sh 로 돎 · "
        "serverSettings.json · 이미 있는 프로젝트면 서버로 지정)\n"
        "  jdh new lib <id>                 라이브러리 틀 만들기\n"
        "  jdh lib check [폴더]             선언과 C 구현이 맞는지 검사 (컴파일해 봄)\n"
        "  jdh lib build [폴더] [-o 파일]   라이브러리 폴더를 .jbx 하나로 굽기\n"
        "  jdh lib add <.jbx> [프로젝트]    프로젝트의 lib/ 에 적용\n"
        "  jdh lib list [프로젝트]          적용된 라이브러리 보기\n"
        "  jdh lib remove <id> [프로젝트]   프로젝트에서 빼기\n"
        "  jdh build exe [프로젝트] [-o 파일] [--console]  Windows 실행 파일 만들기 (라이브러리 포함 · --console = 디버그 창 같이)\n"
        "  jdh check [프로젝트] [파일]      실행하지 않고 검사만 — JB · C · C++ · js · py · json · C# (오류는 ✖ 파일:줄 · 파일을 주면 그 파일부터 · --all = 모든 .jb)\n"
        "  jdh lock [프로젝트]              검수가 끝난 프로젝트를 잠금 (jdh.lock: JDH 판 · 파이썬 꾸러미 · 파일마다 해시) — 하나라도 바뀌면 run · build 를 거절\n"
        "  jdh verify [프로젝트]            잠근 뒤 바뀐 파일 보기 (그대로면 0 · 바뀌었으면 1)\n"
        "  jdh build html [프로젝트] [-o 파일] [--lang ko] [--ram auto|MB]  브라우저에서 따로 여는 HTML 만들기\n"
        "  jdh build apk [프로젝트 | --html 파일 [--editor]] [-o 파일] [--label 앱 이름] [--pkg com.example.game] "
        "[--version-code N] [--version-name 1.0]\n"
        "                [--orientation auto|landscape|portrait] [--icon 그림.png] [--lang ko] [--ram auto|MB]  Android 앱 (APK) 만들기\n"
        "  jdh build aab [프로젝트] [jdh build apk 와 같은 옵션]  Google Play 에 올리는 파일 (AAB) 만들기 (같은 서명 키)\n"
        "  jdh build deck [프로젝트] [-o 파일.zip]  스팀 덱 (리눅스 실행 파일 + 전체 화면으로 켜는 run.sh)\n"
        "  jdh build switch [프로젝트] [-o 파일.nro]  닌텐도 스위치 홈브루 — devkitPro 를 먼저 설치 (정식 게임이 아님)\n"
        "  jdh build port [프로젝트] [--console switch|xbox|ps] [-o 파일.zip]  콘솔 정식 이식용 소스 묶음 (승인받은 뒤의 SDK 로 컴파일)\n"
        "  jdh apk-key [path | export <파일> | import <파일>]  APK 서명 키 (웹 판의 키 파일과 같은 꼴)\n"
        "  jdh run [프로젝트] [--main 파일.jb] [--debug] [--shot 그림.png|.bmp --shot-at ms --size WxH --hide "
        "--mute]  main (또는 그 파일) 실행 (이 창에 print · 서버는 Ctrl+C 로 끝냄 · run.bat · server.bat 이 부름 · --debug = "
        "디버거 · --shot … = 미리보기 그림만 찍고 끝냄 · <이름>-preview.exe)\n"
        "  jdh port [open|close|list|firewall|router] [포트]  PortBreaker — 공유기 포트 포워딩 (UPnP) · 진단 (jdh port help)\n"
        "  jdh open [폴더|파일]              JawBreaker Dev. 열기 (리눅스: 그 프로젝트 · 파일로)\n"
        "  jdh update [--yes] [--repair]    새 버전 확인 · 업데이트 (변경 목록으로 바뀐 파일만 받음 · --repair = 설치된 파일을 모두 검사해 깨진 것도 고침)");
}
#ifdef PB_STANDALONE
/* ---------- PortBreaker.exe — jdh 없이 따로 받는 포트 포워딩 도구 (마인크래프트 서버 등 · 0.9.2) ----------
 *   PortBreaker [포트] · open · close · list · firewall · router  = jdh port 와 같음
 *   인자 없이 (더블클릭) = 메뉴: 포트 · TCP/UDP 를 고르고 진단 · 열기 · 닫기 … (창이 바로 닫히지 않게) */
static int pbAsk(const char *q, char *buf, int n) {
    printf("%s", q);
    fflush(stdout);
    if (!fgets(buf, n, stdin)) return 0;
    buf[strcspn(buf, "\r\n")] = 0;
    return 1;
}

static int pbMenu(void) {
    char b[64];
    int port = 0;
    const char *proto = "TCP";
    puts("PortBreaker " JDH_VERSION " — 공유기 포트 포워딩 (UPnP)\n"
         "  게임 · 마인크래프트 서버처럼 밖에서 들어와야 하는 포트를 공유기에 엽니다.\n"
         "  예) 마인크래프트 자바판 25565 TCP · 베드락판 19132 UDP\n");
    for (;;) {
        if (!pbAsk("포트 번호 (1 ~ 65535): ", b, sizeof b)) return 0;
        port = atoi(b);
        if (port >= 1 && port <= 65535) break;
        puts("  1 ~ 65535 사이의 수를 넣으십시오.");
    }
    if (!pbAsk("1 = TCP (기본) · 2 = UDP: ", b, sizeof b)) return 0;
    if (b[0] == '2' || !strcasecmp(b, "udp")) proto = "UDP";
    for (;;) {
        printf(
            "\n[포트 %d %s]\n  1 진단   2 열기 (이 창을 닫으면 닫힘)   3 영구로 열기   4 닫기\n  5 목록   6 방화벽 허용 (관리자)   7 공유기 관리 페이지   8 포트 바꾸기   0 끝\n",
            port, proto);
        if (!pbAsk("> ", b, sizeof b)) return 0;
        switch (b[0]) {
            case '1': cmdPortCheck(port, proto); break;
            case '2':
                puts("열어 둔 동안 이 창을 닫지 마십시오 — Ctrl+C 를 누르거나 창을 닫으면 포트를 닫습니다.");
                PB_STOP = 0;
                cmdPortOpen(port, proto, 1, NULL);
                PB_STOP = 0;
                break;
            case '3': cmdPortOpen(port, proto, 2, NULL); break;
            case '4': cmdPortClose(port, proto); break;
            case '5': cmdPortList(); break;
            case '6': cmdPortFirewall(port, proto, 0); break;
            case '7': {
                PbGw g;
                char gw[64] = "";
                if (pb_find(&g, gw, sizeof gw)) snprintf(gw, sizeof gw, "%s", g.gw);
                else {
                    gw[0] = 0;
                    pb_gateway(gw, sizeof gw);
                }
                if (!gw[0]) {
                    puts("✖ 공유기 주소를 모릅니다");
                    break;
                }
                char url[96];
                snprintf(url, sizeof url, "http://%s/", gw);
                printf("%s\n", url);
#ifdef _WIN32
                ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
#endif
                break;
            }
            case '8':
                for (;;) {
                    if (!pbAsk("포트 번호: ", b, sizeof b)) return 0;
                    int p2 = atoi(b);
                    if (p2 >= 1 && p2 <= 65535) {
                        port = p2;
                        break;
                    }
                }
                if (!pbAsk("1 = TCP · 2 = UDP: ", b, sizeof b)) return 0;
                proto = b[0] == '2' || !strcasecmp(b, "udp") ? "UDP" : "TCP";
                break;
            case '0':
            case 'q':
            case 'Q': return 0;
            default: break;
        }
    }
}
#ifdef _WIN32
#include "../pbgui.inc" /* 인자 없이 열면 창 (콘솔 대신) */
#endif
int main(int argc, char **argv) {
#ifdef _WIN32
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
    if (argc < 2 && !getenv("PB_CONSOLE")) return pbGui();
    { /* 창 프로그램 (-mwindows) — 출력이 파이프 · 파일로 넘어오면 그대로, 아니면 부른 콘솔에 붙어서 찍음 */
        DWORD t = GetFileType(GetStdHandle(STD_OUTPUT_HANDLE));
        if ((t == FILE_TYPE_UNKNOWN || t == FILE_TYPE_CHAR) &&
            (GetConsoleWindow() || AttachConsole(ATTACH_PARENT_PROCESS) || (argc < 2 && AllocConsole()))) {
            if (!freopen("CONOUT$", "w", stdout)) {
            }
            if (!freopen("CONOUT$", "w", stderr)) {
            }
            if (GetFileType(GetStdHandle(STD_INPUT_HANDLE)) != FILE_TYPE_PIPE && !freopen("CONIN$", "r", stdin)) {
            }
        }
    }
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif
    if (argc < 2) return pbMenu();
    if (!strcmp(argv[1], "version") || !strcmp(argv[1], "--version")) {
        puts("PortBreaker " JDH_VERSION);
        return 0;
    }
    char **av = malloc(sizeof(char *) * (size_t)(argc + 2));
    av[0] = argv[0];
    av[1] = "port";
    for (int i = 1; i < argc; i++) av[i + 1] = !strcmp(argv[i], "-h") || !strcmp(argv[i], "--help") ? "help" : argv[i];
    av[argc + 1] = NULL;
    return cmdPort(argc + 1, av);
}

#define main jdh_main_unused
#endif
/* 시범적 기능 (runtime/src/exp.h): JDH_EXPERIMENTAL 이 없으면 Dev. 설정 (%APPDATA%\JDH\dev-settings.txt 의
 * experimental=) 을 읽어 넘김 — 실행 · 검사 · 빌드 (자식 실행기) 가 같은 값을 봄 · 기본 = 꺼짐 (0) */
static void expEnv(void) {
    const char *v = getenv("JDH_EXPERIMENTAL");
    if (v && *v) return;
    int on = 0;
    {
        char *d = cfgDir(), *p = fmtdup("%s/dev-settings.txt", d);
        FILE *f = fopen(p, "rb");
        free(p);
        free(d);
        if (f) {
            char ln[512];
            while (fgets(ln, sizeof ln, f))
                if (!strncmp(ln, "experimental=", 13)) on = atoi(ln + 13) != 0;
            fclose(f);
        }
    }
#ifdef _WIN32
    _putenv(on ? "JDH_EXPERIMENTAL=1" : "JDH_EXPERIMENTAL=0");
#else
    setenv("JDH_EXPERIMENTAL", on ? "1" : "0", 1);
#endif
}
