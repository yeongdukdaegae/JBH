/* j16_port.c — jdh port (공유기 포트 · 방화벽)
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- PortBreaker (jdh port · 0.9.2) — 공유기 포트 포워딩 (UPnP) · 진단 · Windows 방화벽 규칙 ----------
 *   코어는 runtime/src/upnp.c (서버 자동 열기 "upnp": true · Locmitt 와 같은 코드)
 *   jdh port [check] [포트] [tcp|udp]  진단 · open · close · list · firewall · router */
#include "../../runtime/src/upnp.h"
#ifdef PB_STANDALONE
#define PBC "PortBreaker" /* 따로 받는 PortBreaker.exe (jdh 없이 · 마인크래프트 서버 등) */
#else
#define PBC "jdh port"
#endif
static volatile int PB_STOP;
#ifdef _WIN32
static BOOL WINAPI pbCtrl(DWORD t) {
    (void)t;
    PB_STOP = 1;
    return TRUE;
}

static DWORD WINAPI pbStdin(LPVOID a) {
    (void)a;
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    char b[256];
    DWORD got;
    while (ReadFile(h, b, sizeof b - 1, &got, NULL) && got) {
        b[got] = 0;
        if (strstr(b, "stop")) break;
    }
    PB_STOP = 1;
    return 0;
}
#else
#include <signal.h>
#include <poll.h>

static void pbSig(int s) {
    (void)s;
    PB_STOP = 1;
}
#endif
static int pbDefPort(void) { /* 이 폴더의 serverSettings.json 의 port · 없으면 7000 */
    size_t n;
    unsigned char *t = readAll("serverSettings.json", &n);
    int port = 7000;
    if (t) {
        const char *e;
        int ln;
        const char *s = (const char *)t;
        if (n >= 3 && t[0] == 0xEF && t[1] == 0xBB && t[2] == 0xBF) s += 3;
        JV *v = jparse(s, &e, &ln);
        JV *p = jget(v, "port");
        if (p && p->k == J_NUM && p->num >= 1 && p->num <= 65535) port = (int)p->num;
        free(t);
    }
    return port;
}

static int pbFirewallHas(const char *proto, int port) {
#ifdef _WIN32
    char c[200];
    snprintf(c, sizeof c, "netsh advfirewall firewall show rule name=\"PortBreaker %s %d\" >nul 2>nul", proto, port);
    return system(c) == 0;
#else
    (void)proto;
    (void)port;
    return -1;
#endif
}

static void pbDesc(char *out,
                   int n) { /* 공유기 목록에 보일 이름: JawBreaker:<프로젝트> (XML 에 넣을 수 있게 <>&" 는 뺌) */
    char *nm = isFile("project.jbs") ? projName(".") : NULL;
    snprintf(out, (size_t)n, "JawBreaker:%s", nm ? nm : "PortBreaker");
    free(nm);
    for (char *q = out; *q; q++)
        if (strchr("<>&\"'", *q)) *q = '_';
}

static int pbFind(PbGw *g, int quiet) {
    char why[200];
    if (pb_find(g, why, sizeof why)) return 1;
    if (!quiet) fprintf(stderr, "✖ %s\n", why);
    return 0;
}

static int cmdPortCheck(int port, const char *proto) {
    PbGw g;
    char why[200], ext[64] = "", pub[64] = "", gw[64] = "";
    PbEntry e;
    int found = pb_find(&g, why, sizeof why), have = 0;
    printf("PortBreaker — 포트 %d (%s)\n", port, proto);
    if (found) {
        snprintf(gw, sizeof gw, "%s", g.gw);
        pb_extip(&g, ext, sizeof ext);
        have = pb_get(&g, proto, port, &e);
    } else pb_gateway(gw, sizeof gw);
    char lan[64] = "";
    if (found && g.lan[0]) snprintf(lan, sizeof lan, "%s", g.lan);
    int stun = pb_stun(PB_STUN, pub, sizeof pub);
    printf("  이 PC 의 주소          %s\n", lan[0] ? lan : "(모름)");
    printf("  공유기                 %s%s\n", gw[0] ? gw : "(모름)", found ? "  · UPnP 켜짐" : "");
    if (!found) printf("  ✖ %s\n", why);
    if (found) printf("  공유기의 바깥 주소     %s\n", ext[0] ? ext : "(공유기가 알려 주지 않음)");
    printf("  공인 주소 (STUN)       %s\n", stun ? pub : "(알 수 없음 — 인터넷에 연결되지 않았거나 STUN 이 막힘)");
    int fw = pbFirewallHas(proto, port);
    if (fw >= 0)
        printf("  방화벽 규칙            %s\n", fw ? "있음 (PortBreaker 규칙)"
                                                   : "없음 — 서버를 처음 열 때 Windows 가 묻거나 막을 수 있음 · " PBC
                                                     " firewall 로 추가");
#ifndef _WIN32
    printf("  방화벽                 리눅스는 직접 확인 — " PBC " firewall %d 이 명령을 알려 줌%s\n", port,
           port < 1024 ? " · ⚠ 1024 아래 포트는 root 권한 필요" : "");
#endif
    if (found) {
        if (have)
            printf("  공유기에 열린 포트     있음 → %s:%d%s%s (%s)\n", e.client, e.in, e.lease ? "" : " · 영구",
                   e.enabled ? "" : " · 꺼짐", e.desc);
        else printf("  공유기에 열린 포트     없음\n");
    }
    printf("\n");
    int ek = pb_ip_kind(ext), pk = pb_ip_kind(pub), lk = pb_ip_kind(lan);
    if (!stun && !found) {
        printf("✖ 인터넷 연결을 확인할 수 없습니다 (STUN 도 공유기도 응답 없음)\n");
        return 1;
    }
    if (lk == 0 && stun && !strcmp(lan, pub)) {
        printf(
            "✔ 이 PC 가 공인 주소를 직접 가집니다 (공유기 없음) — 포워딩은 필요 없고 방화벽만 열면 됩니다\n   인터넷 주소: ws://%s:%d\n",
            pub, port);
        return 0;
    }
    if (found && ek == 2) {
        printf(
            "✖ 통신사 NAT (CGNAT) — 공유기의 바깥 주소 %s 이(가) 100.64.x.x 대역입니다.\n   포워딩해도 인터넷에서 들어올 수 없습니다. 통신사에 공인 IP 를 요청하거나, 같은 네트워크에서만 쓰십시오.\n",
            ext);
        return 1;
    }
    if (found && ek == 1) {
        printf(
            "✖ 이중 공유기 — 공유기의 바깥 주소 %s 이(가) 사설 주소입니다 (공유기 앞에 또 공유기 · 모뎀).\n   앞쪽 공유기에서도 같은 포트를 이 공유기 (%s) 로 포워딩하거나, 앞쪽을 브리지 모드로 바꾸십시오.\n",
            ext, ext);
        return 1;
    }
    if (found && ek == 0 && stun && strcmp(ext, pub)) {
        printf(
            "⚠ 공유기의 바깥 주소 (%s) 와 공인 주소 (%s) 가 다릅니다 — 공유기 바깥에 또 NAT 가 있습니다 (통신사 NAT · 회사 · 학교 망).\n   포워딩해도 인터넷에서 들어오지 못할 가능성이 큽니다.\n",
            ext, pub);
        return 1;
    }
    if (stun && pk == 2) {
        printf("✖ 통신사 NAT (CGNAT) — 공인 주소가 100.64.x.x 입니다. 포워딩으로는 들어올 수 없습니다.\n");
        return 1;
    }
    if (found && have && lan[0] && !strcmp(e.client, lan)) {
        printf(
            "✔ 열려 있습니다 — 인터넷 주소: ws://%s:%d\n   정말 들어오는지는 다른 네트워크 (휴대폰 데이터 등) 에서 접속해 확인하십시오 (자기 자신으로는 확인할 수 없음).\n",
            ext[0] ? ext : pub, port);
        return 0;
    }
    if (found && have) {
        printf(
            "⚠ 그 포트는 이미 다른 기기 (%s) 로 열려 있습니다 — 다른 포트를 쓰거나 공유기 관리 페이지 (http://%s/) 에서 정리하십시오\n",
            e.client, gw);
        return 1;
    }
    if (found) {
        printf("✔ 포워딩할 수 있습니다 — " PBC
               " open %d%s   (서버는 serverSettings.json 에 \"upnp\": true 로 켤 때마다 자동)\n",
               port, strcmp(proto, "TCP") ? " udp" : "");
        return 0;
    }
    printf(
        "⚠ UPnP 로 열 수 없습니다 — 공유기 관리 페이지에서 직접 포워딩하십시오:\n   주소 http://%s/  ·  내부 주소 %s  ·  포트 %d  ·  %s\n",
        gw[0] ? gw : "공유기 주소", lan[0] ? lan : "이 PC", port, proto);
    return 1;
}

/* mode 0 = 2시간 · 1 = --hold · 2 = --forever */
static int cmdPortOpen(int port, const char *proto, int mode, const char *descArg) {
    PbGw g;
    if (!pbFind(&g, 0)) {
        char gw[64] = "";
        pb_gateway(gw, sizeof gw);
        fprintf(stderr, "  공유기 관리 페이지 (http://%s/) 에서 직접 포워딩하십시오 — " PBC " 로 진단\n",
                gw[0] ? gw : "공유기 주소");
        return 1;
    }
    if (!g.lan[0]) {
        fprintf(stderr, "✖ 이 PC 의 같은 네트워크 주소를 모릅니다\n");
        return 1;
    }
    char desc[128], why[200];
    if (descArg) {
        snprintf(desc, sizeof desc, "%s", descArg);
        for (char *q = desc; *q; q++)
            if (strchr("<>&\"'", *q)) *q = '_';
    } else pbDesc(desc, sizeof desc);
    int used = 0;
    if (!pb_add(&g, proto, port, g.lan, desc, mode == 2 ? 0 : 7200, &used, why, sizeof why)) {
        fprintf(stderr, "✖ %s\n", why);
        return 1;
    }
    char ext[64] = "";
    pb_extip(&g, ext, sizeof ext);
    printf("✔ 공유기 (%s) 에 포트 %d (%s) 을(를) 열었습니다 → %s:%d  [%s]\n", g.gw, port, proto, g.lan, port, desc);
    if (ext[0])
        printf("  인터넷 주소: %s:%d%s\n", ext, port,
               pb_ip_kind(ext) ? "  ⚠ 사설 · 통신사 주소 — 밖에서는 못 들어올 수 있음 (" PBC " 로 진단)" : "");
    if (mode == 2 || !used)
        printf("  영구로 열었습니다 — 다 쓰면 " PBC " close %d%s\n", port, strcmp(proto, "TCP") ? " udp" : "");
    else if (mode == 0)
        printf("  2시간 뒤 저절로 닫힙니다 (계속 열어 두기 = --hold · 영구 = --forever · 지금 닫기 = " PBC
               " close %d)\n",
               port);
    fflush(stdout);
    if (mode != 1) return 0;
#ifdef _WIN32
    SetConsoleCtrlHandler(pbCtrl, TRUE);
    int pipeIn = GetFileType(GetStdHandle(STD_INPUT_HANDLE)) == FILE_TYPE_PIPE;
    /* 띄운 쪽 (Dev. · 서버) 이 끝나면 파이프가 닫힘 → 닫기 */
    if (pipeIn) CloseHandle(CreateThread(NULL, 0, pbStdin, NULL, 0, NULL));
#else
    signal(SIGINT, pbSig);
    signal(SIGTERM, pbSig);
    struct stat st;
    int pipeIn = !fstat(0, &st) && (S_ISFIFO(st.st_mode) || S_ISSOCK(st.st_mode));
#endif
    printf(pipeIn ? "  열어 두는 중 — 띄운 프로그램 (서버 · Dev.) 이 끝나면 닫습니다\n"
                  : "  열어 두는 중 — Ctrl+C 로 끝내면 닫습니다\n");
    fflush(stdout);
    time_t last = time(NULL);
    while (!PB_STOP) {
#ifdef _WIN32
        Sleep(500);
#else
        if (pipeIn) {
            struct pollfd pf = {0, POLLIN, 0};
            if (poll(&pf, 1, 500) > 0) {
                char b[256];
                ssize_t k = read(0, b, sizeof b - 1);
                if (k <= 0) break;
                b[k] = 0;
                if (strstr(b, "stop")) break;
            }
        } else usleep(500000);
#endif
        if (used && time(NULL) - last >= 3000) { /* 임대 2시간 → 50분마다 다시 */
            if (!pb_add(&g, proto, port, g.lan, desc, 7200, &used, why, sizeof why)) {
                fprintf(stderr, "⚠ 다시 열지 못했습니다: %s\n", why);
            }
            last = time(NULL);
        }
    }
    (void)pipeIn;
    int ok = pb_del(&g, proto, port) || pb_del(&g, proto, port);
    if (ok) printf("✔ 포트 %d (%s) 을(를) 닫았습니다\n", port, proto);
    else
        fprintf(stderr,
                "⚠ 포트 %d (%s) 을(를) 닫지 못했습니다 — %s 뒤 저절로 닫힙니다 (지금 닫기 = " PBC " close %d)\n", port,
                proto, used ? "2시간" : "공유기를 다시 켜면", port);
    fflush(stdout);
    return ok ? 0 : 1;
}

static int cmdPortClose(int port, const char *proto) {
    PbGw g;
    if (!pbFind(&g, 0)) return 1;
    PbEntry e;
    if (!pb_get(&g, proto, port, &e)) {
        printf("  포트 %d (%s) 은(는) 공유기에 열려 있지 않습니다\n", port, proto);
        return 0;
    }
    if (!pb_del(&g, proto, port)) {
        fprintf(stderr, "✖ 공유기가 포트 %d 을(를) 닫아 주지 않았습니다\n", port);
        return 1;
    }
    printf("✔ 포트 %d (%s) 을(를) 닫았습니다 (%s:%d · %s)\n", port, proto, e.client, e.in, e.desc);
    return 0;
}

static int cmdPortList(void) {
    PbGw g;
    if (!pbFind(&g, 0)) return 1;
    printf("공유기 %s 에 열린 포워딩 (★ = JawBreaker 가 연 것 · 이 PC = %s)\n", g.gw, g.lan);
    int n = 0;
    for (int i = 0; i < 256; i++) {
        PbEntry e;
        if (!pb_entry(&g, i, &e)) break;
        int mine = !strncmp(e.desc, "JawBreaker", 10) || !strcmp(e.desc, "Locmitt");
        printf("  %s %-4s %5d → %s:%d%s%s  %s%s\n", mine ? "★" : " ", e.proto, e.ext, e.client, e.in,
               e.lease ? "" : " · 영구", e.enabled ? "" : " · 꺼짐", e.desc,
               !strcmp(e.client, g.lan) ? "  (이 PC)" : "");
        n++;
    }
    if (!n) printf("  (없음)\n");
    return 0;
}

static int cmdPortFirewall(int port, const char *proto, int remove) {
#ifdef _WIN32
    wchar_t args[300];
    if (remove) _snwprintf(args, 300, L"advfirewall firewall delete rule name=\"PortBreaker %hs %d\"", proto, port);
    else
        _snwprintf(
            args, 300,
            L"advfirewall firewall add rule name=\"PortBreaker %hs %d\" dir=in action=allow protocol=%hs localport=%d",
            proto, port, proto, port);
    args[299] = 0;
    if (!remove && pbFirewallHas(proto, port)) {
        printf("  방화벽 규칙 'PortBreaker %s %d' 이(가) 이미 있습니다\n", proto, port);
        return 0;
    }
    printf("  관리자 권한을 묻는 창이 뜹니다 (Windows 방화벽 규칙 %s)\n", remove ? "지우기" : "추가");
    fflush(stdout);
    SHELLEXECUTEINFOW se;
    ZeroMemory(&se, sizeof se);
    se.cbSize = sizeof se;
    se.fMask = SEE_MASK_NOCLOSEPROCESS;
    se.lpVerb = L"runas";
    se.lpFile = L"netsh.exe";
    se.lpParameters = args;
    se.nShow = SW_HIDE;
    if (!ShellExecuteExW(&se) || !se.hProcess) {
        fprintf(stderr, "✖ 관리자 권한을 받지 못했습니다 (취소)\n");
        return 1;
    }
    WaitForSingleObject(se.hProcess, 30000);
    DWORD code = 1;
    GetExitCodeProcess(se.hProcess, &code);
    CloseHandle(se.hProcess);
    if (code) {
        fprintf(stderr, "✖ 방화벽 규칙을 %s 못했습니다 (netsh %lu)\n", remove ? "지우지" : "만들지",
                (unsigned long)code);
        return 1;
    }
    printf("✔ 방화벽 규칙 'PortBreaker %s %d' 을(를) %s\n", proto, port,
           remove ? "지웠습니다" : "만들었습니다 (들어오는 연결 허용)");
    return 0;
#else
    /* 리눅스: 관리자 권한 (sudo) 이 필요한 명령은 jdh 가 직접 돌리지 않고 알려 줌 — 배포판마다 방화벽이 다름 (ufw ·
     * firewalld · 없음) */
    /* ufw · firewalld 는 소문자 (tcp) */
    char pl[8];
    snprintf(pl, sizeof pl, "%s", proto);
    for (char *q = pl; *q; q++) *q = (char)tolower((unsigned char)*q);
    proto = pl;
    printf("  리눅스의 방화벽은 jdh 가 직접 바꾸지 않습니다. 쓰는 방화벽에 맞춰 아래 명령을 실행하십시오.\n");
    printf("    ufw (Ubuntu · Debian · Mint)   sudo ufw %s%d/%s\n", remove ? "delete allow " : "allow ", port, proto);
    printf(
        "    firewalld (Fedora · RHEL)      sudo firewall-cmd --permanent --%s-port=%d/%s && sudo firewall-cmd --reload\n",
        remove ? "remove" : "add", port, proto);
    printf("  방화벽이 꺼져 있으면 (sudo ufw status = inactive) 따로 할 일이 없습니다.\n");
    if (port < 1024)
        printf(
            "  ⚠ 1024 아래 포트는 root 권한이 있어야 열 수 있습니다 — 서버는 1024 이상 (예: 7000 · 8080) 을 쓰십시오.\n");
    return 0;
#endif
}

static int cmdPort(int argc, char **argv) {
    const char *sub = argc > 2 && !isdigit((unsigned char)argv[2][0]) ? argv[2] : "check";
    int i0 = !strcmp(sub, "check") && !(argc > 2 && !strcmp(argv[2], "check")) ? 2 : 3;
    int port = 0, mode = 0, remove = 0;
    const char *proto = "TCP", *desc = NULL;
    for (int i = i0; i < argc; i++) {
        const char *x = argv[i];
        if (!strcasecmp(x, "tcp")) proto = "TCP";
        else if (!strcasecmp(x, "udp")) proto = "UDP";
        else if (!strcmp(x, "--hold")) mode = 1;
        else if (!strcmp(x, "--forever")) mode = 2;
        else if (!strcmp(x, "--remove")) remove = 1;
        else if (!strcmp(x, "--desc")) {
            if (++i >= argc) die("--desc 뒤에 글이 필요합니다");
            desc = argv[i];
        } else if (isdigit((unsigned char)x[0])) {
            port = atoi(x);
            if (port < 1 || port > 65535) die("포트는 1 ~ 65535 입니다: %s", x);
        } else die("알 수 없는 것입니다: %s (" PBC " help)", x);
    }
    if (!port) port = pbDefPort();
    if (!strcmp(sub, "check")) return cmdPortCheck(port, proto);
    if (!strcmp(sub, "open")) return cmdPortOpen(port, proto, mode, desc);
    if (!strcmp(sub, "close")) return cmdPortClose(port, proto);
    if (!strcmp(sub, "list")) return cmdPortList();
    if (!strcmp(sub, "firewall")) return cmdPortFirewall(port, proto, remove);
    if (!strcmp(sub, "router")) {
        PbGw g;
        char gw[64] = "";
        if (pb_find(&g, gw, sizeof gw)) snprintf(gw, sizeof gw, "%s", g.gw);
        else pb_gateway(gw, sizeof gw);
        if (!gw[0]) {
            fprintf(stderr, "✖ 공유기 주소를 모릅니다\n");
            return 1;
        }
        printf("http://%s/\n", gw);
        return 0;
    }
    puts(
        "PortBreaker — 공유기 포트 포워딩 (UPnP)\n"
        "  " PBC
        " [포트] [tcp|udp]                 진단 (이 PC · 공유기 · 바깥 주소 · 공인 주소 · 통신사 NAT · 이중 공유기 · 방화벽) "
        "· 포트 기본 = serverSettings.json 의 port (없으면 7000)\n"
        "  " PBC
        " open <포트> [tcp|udp] [--hold | --forever] [--desc 이름]  공유기에 포트 열기 (2시간 · --hold = 끝낼 때까지 열어 두고 닫음 · --forever = 영구)\n"
        "  " PBC " close <포트> [tcp|udp]           닫기\n"
        "  " PBC " list                             공유기에 열린 포워딩 (★ = JawBreaker 가 연 것)\n"
        "  " PBC " firewall <포트> [tcp|udp] [--remove]  Windows 방화벽 규칙 (관리자 권한)\n"
        "  " PBC " router                           공유기 관리 페이지 주소\n"
        "  서버: serverSettings.json 에 \"upnp\": true 면 켤 때 열고 끌 때 닫음");
    return strcmp(sub, "help") ? 2 : 0;
}
#ifndef _WIN32
static int devLaunch(const char *a1,
                     const char *a2) { /* 리눅스 Dev. (jdh 옆 jbdev) 를 띄움 — 터미널과 떨어져 (setsid) */
    char *dev = EXEDIR ? fmtdup("%s/jbdev", EXEDIR) : xdup("jbdev");
    if (EXEDIR && access(dev, X_OK)) die("jbdev 가 없습니다: %s (리눅스 Dev. 는 0.10.1 묶음부터 들어 있습니다)", dev);
    if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY"))
        die("화면 (DISPLAY) 이 없습니다 — 바탕화면 세션에서 실행하십시오");
    pid_t p = fork();
    if (p < 0) die("JawBreaker Dev. 를 열 수 없습니다");
    if (p == 0) {
        setsid();
        if (fork() == 0) {
            int nul = open("/dev/null", O_RDWR);
            if (nul >= 0) {
                dup2(nul, 0);
                dup2(nul, 1);
                dup2(nul, 2);
            }
            const char *av[4] = {dev, a1, a2, NULL};
            if (!a1) av[1] = NULL;
            else if (!a2) av[2] = NULL;
            execv(dev, (char *const *)av);
            _exit(127);
        }
        _exit(0);
    }
    int st = 0;
    waitpid(p, &st, 0);
    free(dev);
    return 0;
}
#endif
static int cmdOpen(const char *arg) {
#ifndef _WIN32
    if (arg) {
        char *rp = realpath(arg, NULL);
        if (!rp) die("없는 경로입니다: %s", arg);
        devLaunch(rp, NULL);
        free(rp);
    } else devLaunch(NULL, NULL);
    printf("✔ JawBreaker Dev. 를 열었습니다\n");
    return 0;
#else
    (void)arg;
    char exe[MAX_PATH];
    DWORD n = GetModuleFileNameA(NULL, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) die("jdh 의 위치를 알 수 없습니다");
    char *sl = strrchr(exe, '\\');
    if (sl) *sl = 0;
    char *dev = fmtdup("%s\\jbdev.exe", exe);
    if (!isFile(dev)) die("jbdev.exe 가 없습니다: %s", dev);
    if ((INT_PTR)ShellExecuteA(NULL, "open", dev, NULL, NULL, SW_SHOWNORMAL) <= 32)
        die("JawBreaker Dev. 를 열 수 없습니다");
    return 0;
#endif
}
